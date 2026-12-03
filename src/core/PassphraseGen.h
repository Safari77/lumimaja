/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */
// PassphraseGen.h
//-----------------------------------------------------------------------------

#ifndef _PASSPHRASEGEN_H
#define _PASSPHRASEGEN_H

#include <cstddef>
#include "StringX.h"

namespace PWSPassphrase {

  constexpr size_t MIN_WORDS = 1;
  constexpr size_t DEFAULT_WORDS = 6;
  constexpr size_t MAX_WORDS = 20;

  struct Options {
    size_t wordCount = DEFAULT_WORDS;
    wchar_t separator = L'-';
    bool capitalize = false;
    bool appendDigit = false;
  };

  size_t WordlistSize() noexcept;
  const char *WordAt(size_t index) noexcept;
  double EstimateEntropyBits(const Options &opts) noexcept;
  StringX Generate(const Options &opts);

} // namespace PWSPassphrase

#endif /* _PASSPHRASEGEN_H */
