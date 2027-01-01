#include <kys/map_effects/artwork_io.hpp>
#include <SDL3_image/SDL_image.h>

namespace kys::map_effects
{
SDL_Surface* loadSurfaceFromFile(const std::string& path) { return IMG_Load(path.c_str()); }

SDL_Surface* loadSurfaceFromMem(const char* bytes, int length)
{
    SDL_IOStream* stream = SDL_IOFromConstMem(bytes, length);
    return stream ? IMG_Load_IO(stream, true) : nullptr;
}
}
