/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */
// PassphraseGen.cpp
//-----------------------------------------------------------------------------

#include "PassphraseGen.h"

#include <sodium.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace PWSPassphrase {

namespace {

#include "eff_wordlist.inc"
#include "de_wordlist.inc"
#include "latin_wordlist.inc"

struct WordlistView {
  const char *const *words;
  size_t count;
};

WordlistView GetWordlistView(Wordlist list) noexcept
{
  switch (list) {
    case Wordlist::German:
      return {kDeWordlist.data(), kDeWordlist.size()};
    case Wordlist::Latin:
      return {kLatinWordlist.data(), kLatinWordlist.size()};
    case Wordlist::EnglishEff:
    default:
      return {kEffWordlist.data(), kEffWordlist.size()};
  }
}

} // namespace

size_t WordlistSize(Wordlist list) noexcept
{
  return GetWordlistView(list).count;
}

const char *WordAt(size_t index, Wordlist list) noexcept
{
  const WordlistView view = GetWordlistView(list);
  if (index >= view.count) {
    return nullptr;
  }
  return view.words[index];
}

const wchar_t *WordlistDisplayName(Wordlist list) noexcept
{
  switch (list) {
    case Wordlist::German:
      return L"German";
    case Wordlist::Latin:
      return L"Latin Diceware";
    case Wordlist::EnglishEff:
    default:
      return L"English EFF";
  }
}

double EstimateEntropyBits(const Options &opts) noexcept
{
  const size_t n = std::clamp(opts.wordCount, MIN_WORDS, MAX_WORDS);
  const size_t listSize = WordlistSize(opts.wordlist);
  double bits = static_cast<double>(n) * std::log2(static_cast<double>(listSize));
  if (opts.appendDigit) {
    bits += std::log2(10.0);
  }
  return bits;
}

StringX Generate(const Options &opts)
{
  const size_t n = std::clamp(opts.wordCount, MIN_WORDS, MAX_WORDS);
  const WordlistView view = GetWordlistView(opts.wordlist);
  const uint32_t listSize = static_cast<uint32_t>(view.count);

  StringX result;
  result.reserve(n * 10 + (opts.appendDigit ? 1 : 0));

  for (size_t i = 0; i < n; ++i) {
    if (i > 0 && opts.separator != L'\0') {
      result.push_back(opts.separator);
    }
    const uint32_t idx = randombytes_uniform(listSize);
    const char *word = view.words[idx];
    const size_t len = std::strlen(word);
    for (size_t j = 0; j < len; ++j) {
      wchar_t ch = static_cast<wchar_t>(static_cast<unsigned char>(word[j]));
      if (j == 0 && opts.capitalize && ch >= L'a' && ch <= L'z') {
        ch = static_cast<wchar_t>(ch - L'a' + L'A');
      }
      result.push_back(ch);
    }
  }

  if (opts.appendDigit) {
    const uint32_t digit = randombytes_uniform(10u);
    result.push_back(static_cast<wchar_t>(L'0' + digit));
  }

  return result;
}

} // namespace PWSPassphrase
