// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "apollo/aligner/align_record.hpp"

namespace apollo::aligner {

/// the old service wrote records with the JSON library in two modes, and both must come out byte for byte:
/// files on disk leave out fields that still hold their default (null, or alignVersion 0), while HTTP answers
/// spell every field out.
enum class Defaults { Omit, Include };

/// The record as one line of JSON, fields in declaration order.
std::string recordJson(const AlignRecord& record, Defaults defaults);

/// GET /v1/words body: `{"status":"...","record":{...}}` or `{"status":"...","record":null}`.
std::string wordsResponseJson(std::string_view status, const std::optional<AlignRecord>& record);

/// nullopt when the text is not a record (bad JSON, a missing required field, an unknown status).
/// Unknown fields are ignored and a missing alignVersion reads as 0, as in the old service.
std::optional<AlignRecord> parseRecord(std::string_view text);

/// A float spelled the way the old runtime's Float.toString does: "0.0", "0.525", "0.23438352", "1.0E-4".
std::string javaFloat(float value);

}  // namespace apollo::aligner
