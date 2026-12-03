/*
* Copyright (c) 2003-2026 Rony Shapiro <ronys@pwsafe.org>.
* All rights reserved. Use of the code is allowed under the
* Artistic License 2.0 terms, as specified in the LICENSE file
* distributed with this code, or available from
* http://www.opensource.org/licenses/artistic-license-2.0.php
* Contributed by Ashley R. Thomas, 18-Oct-2023
*/
// TotpCore.h
//-----------------------------------------------------------------------------

#ifndef _TOTPCORE_H
#define _TOTPCORE_H

#include <stdint.h>
#include <ctime>
#include <string>

#include "StringX.h"

/**
 * TOTP-SHA1 (RFC 6238 / RFC 4226 / RFC 4648 Base32) support connecting
 * Lumimaja Core/UI with TOTP code generation.
 */

class CItemData;

namespace PWSTotp {

  enum TOTP_Result {
    Success = 0,
    InvalidTotpConfiguration = 2,
    TotpKeyNotFound = 3,
    InvalidCharactersInKey = 4,
    KeyBase32DecodingFailure = 5,
  };

  constexpr uint32_t TOTP_INVALID_AUTH_CODE = 0;
  constexpr uint8_t TOTP_DEFAULT_AUTH_CODE_LENGTH = 6;
  constexpr uint8_t TOTP_DEFAULT_TIME_STEP_SECONDS = 30;

  std::wstring GetTotpErrorString(TOTP_Result r);
  void GetCurrentTotpIntervalInformation(uint8_t time_step_seconds, time_t start_time,
                                         time_t& time_now, double& ratio_expired);
  TOTP_Result GenerateTotpCodeAtTime(const StringX& base32Key, time_t timeNow,
                                     uint32_t& totpCode);
  TOTP_Result GetNextTotpAuthCode(const CItemData& data, uint32_t& totpCode,
                                  time_t* pBasisTimeNow = nullptr,
                                  double* pRatioExpired = nullptr);
  StringX TotpCodeToString(uint32_t totp_auth_code);
  TOTP_Result GetNextTotpAuthCodeString(const CItemData& data, StringX& totpAuthCodeStr,
                                        time_t* pBasisTimeNow = nullptr,
                                        double* pRatioExpired = nullptr);
  TOTP_Result ValidateTotpKey(const StringX& base32Key);
  TOTP_Result ValidateTotpConfiguration(const CItemData& data,
                                        time_t* pBasisTimeNow = nullptr,
                                        double* pRatioExpired = nullptr);

  bool IsOtpAuthUri(const StringX& text) noexcept;
  TOTP_Result ExtractSecretFromOtpAuthUri(const StringX& uri, StringX& secretOut);
  TOTP_Result BuildOtpAuthUri(const StringX& base32Key,
                              const StringX& title,
                              const StringX& user,
                              StringX& uriOut);
  TOTP_Result BuildOtpAuthUri(const CItemData& data, StringX& uriOut);
}

#endif /* _TOTPCORE_H */
