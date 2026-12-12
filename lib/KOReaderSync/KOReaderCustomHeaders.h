#pragma once

#include <HttpHeader.h>

#include <array>
#include <cstddef>

// Extra HTTP headers sent with every KOReader sync request (an auth proxy token,
// say). Shared by the credential store and the sync client.
constexpr size_t KOREADER_MAX_CUSTOM_HEADERS = 2;
using KOReaderCustomHeaders = std::array<HttpHeader, KOREADER_MAX_CUSTOM_HEADERS>;
