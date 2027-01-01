#pragma once

#include <string>
#include <system_error>
#include <type_traits>

namespace kys::map_effects
{
// Values are stable. Use the code for decisions and what() for diagnostics.
enum class ErrorCode
{
    InvalidArgument = 1,
    NotFound = 2,
    ReadFailed = 3,
    InvalidMetadata = 4,
    UnsupportedVersion = 5,
    InvalidImage = 6,
    RenderFailed = 7,
    NotReady = 8
};

[[nodiscard]] std::error_code make_error_code(ErrorCode code) noexcept;

// std::system_error also derives from std::runtime_error.
class Error final : public std::system_error
{
public:
    Error(ErrorCode code, const std::string& context) : std::system_error(make_error_code(code), context) { }
};
}

template <> struct std::is_error_code_enum<kys::map_effects::ErrorCode> : std::true_type
{
};
