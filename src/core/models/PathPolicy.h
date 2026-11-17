// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#pragma once

#include <QString>

namespace dictapulse {

/// True only if `file` really lives inside `dir` once symbolic links and ".."
/// are resolved. Used to decide whether a model file belongs to DictaPulse
/// (its own download directory) and may be deleted by it; a model that is merely
/// referenced from another directory must never be.
bool isInsideDirectory(const QString& file, const QString& dir);

} // namespace dictapulse
