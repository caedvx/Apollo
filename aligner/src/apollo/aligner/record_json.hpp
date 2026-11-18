// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "apollo/aligner/align_record.hpp"

namespace apollo::aligner {

/// Records are written in two modes, and clients depend on both byte for byte: files on disk leave out fields that
/// still hold their default (null, or alignVersion 0), while HTTP answers spell every field out.
enum class Defaults { Omit, Include };

/// The record as one line of JSON, fields in declaration order.
std::string recordJson(const AlignRecord& record, Defaults defaults);

/// GET /v1/words body: `{"status":"...","record":{...}}` or `{"status":"...","record":null}`.
std::string wordsResponseJson(std::string_view status, const std::optional<AlignRecord>& record);

/// nullopt when the text is not a record (bad JSON, a missing required field, an unknown status).
/// Unknown fields are ignored and a missing alignVersion reads as 0.
std::optional<AlignRecord> parseRecord(std::string_view text);

/// A float in the record files' spelling: the shortest digits that read back exactly, "0.0", "0.525", "0.23438352", "1.0E-4".
std::string recordFloat(float value);

}  // namespace apollo::aligner
