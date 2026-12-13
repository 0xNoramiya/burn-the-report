// SPDX-License-Identifier: MIT
// A structural check run on every file before GDCM reads it. GDCM trusts the lengths a file declares:
// a 7 KB DICOMDIR that declares a 3.7 GB element makes it allocate 3.7 GB (found by fuzz/fuzz_dicom).
// This walks the data set the way a reader would (elements, sequences, items, encapsulated
// fragments) and refuses the file when any declared length runs past the end of what contains it,
// when sequences nest deeper than any real file does, or when a deflated data set inflates past a
// bound. It reads one value, Samples per Pixel, which GDCM asserts on.
#pragma once

#include <QByteArrayView>
#include <QString>

namespace btr::dicom {

/// True when every length in the file fits. `why` says what did not.
bool structureFits(QByteArrayView file, QString* why = nullptr);
bool structureFitsFile(const QString& path, QString* why = nullptr);

/// The deepest sequence nesting accepted. Real data sets nest a few levels.
inline constexpr int kMaxDepth = 24;

}  // namespace btr::dicom
