/*
 * Multi-wordlist (English EFF, German, Latin Diceware) passphrase generator tests.
 */

#include <sodium.h>

#include <cmath>
#include <cstring>
#include <iostream>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#include "PassphraseGen.h"

namespace {

int g_failures = 0;

void Check(bool cond, const char *expr, const char *file, int line)
{
  if (!cond) {
    std::cerr << "FAIL [" << file << ":" << line << "]: " << expr << "\n";
    ++g_failures;
  }
}

#define EXPECT(cond) Check((cond), #cond, __FILE__, __LINE__)

std::vector<std::string> SplitAscii(const StringX &s, wchar_t sep)
{
  std::vector<std::string> parts;
  std::string cur;
  for (wchar_t ch : s) {
    if (ch == sep) {
      parts.push_back(cur);
      cur.clear();
    } else {
      cur.push_back(static_cast<char>(ch));
    }
  }
  parts.push_back(cur);
  return parts;
}

std::unordered_set<std::string> LoadDict(PWSPassphrase::Wordlist list)
{
  std::unordered_set<std::string> dict;
  const size_t n = PWSPassphrase::WordlistSize(list);
  dict.reserve(n);
  for (size_t i = 0; i < n; ++i) {
    dict.insert(PWSPassphrase::WordAt(i, list));
  }
  return dict;
}

void TestWordlistIntegrity()
{
  std::cout << "[1/4] Wordlist integrity (English EFF 1296, German 1296, Latin 7776)...\n";

  struct ListSpec {
    PWSPassphrase::Wordlist list;
    size_t expectedCount;
    bool allowHyphen;
  };

  const ListSpec specs[] = {
    {PWSPassphrase::Wordlist::EnglishEff, 1296, true},
    {PWSPassphrase::Wordlist::German,     1296, false},
    {PWSPassphrase::Wordlist::Latin,      7776, false},
  };

  for (const auto &spec : specs) {
    const size_t n = PWSPassphrase::WordlistSize(spec.list);
    EXPECT(n == spec.expectedCount);
    EXPECT(PWSPassphrase::WordAt(n, spec.list) == nullptr);
    EXPECT(PWSPassphrase::WordlistDisplayName(spec.list) != nullptr);

    std::unordered_set<std::string> seen;
    seen.reserve(n);
    for (size_t i = 0; i < n; ++i) {
      const char *w = PWSPassphrase::WordAt(i, spec.list);
      EXPECT(w != nullptr && w[0] != '\0');
      if (w != nullptr) {
        for (const char *p = w; *p != '\0'; ++p) {
          const bool ok = (*p >= 'a' && *p <= 'z') || (spec.allowHyphen && *p == '-');
          EXPECT(ok);
        }
        seen.insert(w);
      }
    }
    EXPECT(seen.size() == spec.expectedCount);
  }
}

void TestGenerationOptions()
{
  std::cout << "[2/4] Generation across all 3 wordlists, separators, capitalization, and digit...\n";

  for (PWSPassphrase::Wordlist list : {PWSPassphrase::Wordlist::EnglishEff,
                                       PWSPassphrase::Wordlist::German,
                                       PWSPassphrase::Wordlist::Latin}) {
    const auto dict = LoadDict(list);
    for (size_t wc : {size_t(1), size_t(4), size_t(6), size_t(8), size_t(12)}) {
      PWSPassphrase::Options opts;
      opts.wordlist = list;
      opts.wordCount = wc;
      opts.separator = L'_';
      const StringX pp = PWSPassphrase::Generate(opts);
      const auto words = SplitAscii(pp, L'_');
      EXPECT(words.size() == wc);
      for (const auto &w : words) {
        EXPECT(dict.count(w) == 1);
      }
    }
  }

  // Hyphen separator (default; EFF v2 includes "yo-yo" so hyphen count >= wordCount - 1)
  {
    PWSPassphrase::Options opts;
    opts.wordlist = PWSPassphrase::Wordlist::EnglishEff;
    opts.wordCount = 6;
    opts.separator = L'-';
    const StringX pp = PWSPassphrase::Generate(opts);
    size_t hyphens = 0;
    for (wchar_t ch : pp) {
      if (ch == L'-') ++hyphens;
    }
    EXPECT(hyphens >= 5);
  }

  // Space separator + capitalization (German)
  {
    const auto dict = LoadDict(PWSPassphrase::Wordlist::German);
    PWSPassphrase::Options opts;
    opts.wordlist = PWSPassphrase::Wordlist::German;
    opts.wordCount = 5;
    opts.separator = L' ';
    opts.capitalize = true;
    const StringX pp = PWSPassphrase::Generate(opts);
    const auto words = SplitAscii(pp, L' ');
    EXPECT(words.size() == 5);
    for (auto w : words) {
      EXPECT(!w.empty());
      EXPECT(w[0] >= 'A' && w[0] <= 'Z');
      w[0] = static_cast<char>(w[0] - 'A' + 'a');
      EXPECT(dict.count(w) == 1);
    }
  }

  // Append random digit (Latin)
  {
    const auto dict = LoadDict(PWSPassphrase::Wordlist::Latin);
    PWSPassphrase::Options opts;
    opts.wordlist = PWSPassphrase::Wordlist::Latin;
    opts.wordCount = 4;
    opts.separator = L'.';
    opts.appendDigit = true;
    const StringX pp = PWSPassphrase::Generate(opts);
    EXPECT(!pp.empty());
    const wchar_t last = pp.back();
    EXPECT(last >= L'0' && last <= L'9');
    const StringX withoutDigit = pp.substr(0, pp.size() - 1);
    const auto words = SplitAscii(withoutDigit, L'.');
    EXPECT(words.size() == 4);
    for (const auto &w : words) {
      EXPECT(dict.count(w) == 1);
    }
  }

  // No separator
  {
    PWSPassphrase::Options opts;
    opts.wordlist = PWSPassphrase::Wordlist::Latin;
    opts.wordCount = 4;
    opts.separator = L'\0';
    const StringX pp = PWSPassphrase::Generate(opts);
    EXPECT(pp.find(L'-') == StringX::npos);
    EXPECT(pp.find(L' ') == StringX::npos);
    EXPECT(pp.size() >= 12);
  }
}

void TestClampingAndEntropy()
{
  std::cout << "[3/4] Clamping and entropy calculation...\n";
  PWSPassphrase::Options zeroOpts;
  zeroOpts.wordCount = 0;
  EXPECT(!PWSPassphrase::Generate(zeroOpts).empty());

  PWSPassphrase::Options hugeOpts;
  hugeOpts.wordCount = 999;
  hugeOpts.separator = L'_';
  const auto words = SplitAscii(PWSPassphrase::Generate(hugeOpts), L'_');
  EXPECT(words.size() == PWSPassphrase::MAX_WORDS);

  PWSPassphrase::Options effOpts;
  effOpts.wordlist = PWSPassphrase::Wordlist::EnglishEff;
  EXPECT(std::fabs(PWSPassphrase::EstimateEntropyBits(effOpts) - 6.0 * std::log2(1296.0)) < 1e-6);

  PWSPassphrase::Options deOpts;
  deOpts.wordlist = PWSPassphrase::Wordlist::German;
  EXPECT(std::fabs(PWSPassphrase::EstimateEntropyBits(deOpts) - 6.0 * std::log2(1296.0)) < 1e-6);

  PWSPassphrase::Options latOpts;
  latOpts.wordlist = PWSPassphrase::Wordlist::Latin;
  EXPECT(std::fabs(PWSPassphrase::EstimateEntropyBits(latOpts) - 6.0 * std::log2(7776.0)) < 1e-6);

  latOpts.appendDigit = true;
  EXPECT(std::fabs(PWSPassphrase::EstimateEntropyBits(latOpts) -
                   (6.0 * std::log2(7776.0) + std::log2(10.0))) < 1e-6);
}

void TestRandomnessSanity()
{
  std::cout << "[4/4] Randomness uniqueness sanity check...\n";
  for (PWSPassphrase::Wordlist list : {PWSPassphrase::Wordlist::EnglishEff,
                                       PWSPassphrase::Wordlist::German,
                                       PWSPassphrase::Wordlist::Latin}) {
    PWSPassphrase::Options opts;
    opts.wordlist = list;
    opts.wordCount = 6;
    std::set<StringX> samples;
    for (int i = 0; i < 32; ++i) {
      samples.insert(PWSPassphrase::Generate(opts));
    }
    EXPECT(samples.size() == 32);
  }
}

} // namespace

int main()
{
  if (sodium_init() < 0) {
    std::cerr << "FATAL: sodium_init() failed\n";
    return 1;
  }

  TestWordlistIntegrity();
  TestGenerationOptions();
  TestClampingAndEntropy();
  TestRandomnessSanity();

  if (g_failures == 0) {
    std::cout << "ALL PASSPHRASE TESTS PASSED.\n";
    return 0;
  }
  std::cerr << g_failures << " passphrase test assertion(s) FAILED.\n";
  return 1;
}
