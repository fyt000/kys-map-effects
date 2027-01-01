#include <kys/map_effects/error.hpp>

namespace kys::map_effects
{
namespace
{
class Category final : public std::error_category
{
public:
    const char* name() const noexcept override { return "kys.map_effects"; }

    std::string message(int value) const override
    {
        switch (static_cast<ErrorCode>(value))
        {
        case ErrorCode::InvalidArgument: return "invalid argument";
        case ErrorCode::NotFound: return "resource not found";
        case ErrorCode::ReadFailed: return "resource read failed";
        case ErrorCode::InvalidMetadata: return "invalid metadata";
        case ErrorCode::UnsupportedVersion: return "unsupported format version";
        case ErrorCode::InvalidImage: return "invalid image";
        case ErrorCode::RenderFailed: return "rendering failed";
        case ErrorCode::NotReady: return "frame not ready";
        }
        return "unknown map effects error";
    }

    std::error_condition default_error_condition(int value) const noexcept override
    {
        switch (static_cast<ErrorCode>(value))
        {
        case ErrorCode::InvalidArgument: return std::errc::invalid_argument;
        case ErrorCode::NotFound: return std::errc::no_such_file_or_directory;
        case ErrorCode::ReadFailed: return std::errc::io_error;
        case ErrorCode::NotReady: return std::errc::resource_unavailable_try_again;
        default: return std::error_condition(value, *this);
        }
    }
};
}

std::error_code make_error_code(ErrorCode code) noexcept
{
    static const Category category;
    return { static_cast<int>(code), category };
}
}
