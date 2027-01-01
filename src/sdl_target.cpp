#include <kys/map_effects/sdl_target.hpp>
#include <algorithm>
#include <cmath>
#include <kys/map_effects/error.hpp>

namespace kys::map_effects
{
namespace
{
void check(bool ok)
{
    if (!ok) { throw Error(ErrorCode::RenderFailed, std::string("Submit SDL map frame: ") + SDL_GetError()); }
}
}

TextureHandle makeLightTexture(SDL_Renderer* device, bool halo, RenderStats& stats)
{
    constexpr int size = 128;
    auto screen = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_COLOR,
        SDL_BLENDOPERATION_ADD, SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
    TextureHandle light;
    light = SDL_CreateTexture(device, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, size, size);
    if (!light || !SDL_SetTextureScaleMode(light, SDL_SCALEMODE_LINEAR)) { return { }; }
    if (!SDL_SetTextureBlendMode(light, screen) && (halo || !SDL_SetTextureBlendMode(light, SDL_BLENDMODE_ADD)))
        return { };
    std::vector<Uint32> pixels(size * size);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
        {
            const float u = (2 * x + 1) / float(size) - 1, v = (2 * y + 1) / float(size) - 1;
            const float f = std::max(0.f, 1 - u * u - v * v);
            pixels[y * size + x] = 0xff000000u | Uint32(std::lround(f * f * f * (halo ? f : 1.f) * 255)) * 0x010101u;
        }
    if (!stats.update(light, nullptr, pixels.data(), size * 4)) { return { }; }
    return light;
}

bool drawHorizon(SDL_Renderer* renderer, SDL_Color sky, SDL_FRect output, Uint8 opacity)
{
    if (!sky.a) return true;
    constexpr int bands = 16;
    SDL_Vertex vertices[(bands + 1) * 2]{ };
    int indices[bands * 6];
    for (int i = 0; i <= bands; ++i)
    {
        const float d = 1 - float(i) / bands;
        const SDL_FColor color{ sky.r / 255.f, sky.g / 255.f, sky.b / 255.f,
            sky.a * opacity / (255.f * 255.f) * d * d * (3 - 2 * d) };
        for (int j = 0; j < 2; ++j)
            vertices[2 * i + j] = { { output.x + j * output.w, output.y + output.h * .31f * i / bands }, color, { } };
        if (i < bands)
        {
            const int n = 2 * i;
            const int quad[] = { n, n + 1, n + 2, n + 2, n + 1, n + 3 };
            std::copy_n(quad, 6, indices + 6 * i);
        }
    }
    SDL_BlendMode previous;
    if (!SDL_GetRenderDrawBlendMode(renderer, &previous) || !SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND))
        return false;
    const bool ok = SDL_RenderGeometry(renderer, nullptr, vertices, (bands + 1) * 2, indices, bands * 6);
    SDL_SetRenderDrawBlendMode(renderer, previous);
    return ok;
}

void SdlMapTarget::drawAccent(const SpriteDraw& effect, uint8_t alpha)
{
    if (!effect.accent || !effect.blocks || !alpha || effect.clip.w <= 0 || effect.clip.h <= 0) return;
    if (!accentTexture) accentTexture = makeLightTexture(device, false, stats);
    if (!accentTexture) return;
    for (bool sparks : { false, true })
    {
        accentGeometry(
            effect, sparks, effect.clip, output.w / effect.clip.w, output.h / effect.clip.h, vertices, indices);
        if (indices.empty()) continue;
        const float intensity = alpha / 255.f;
        for (auto& v : vertices)
        {
            v.position.x += output.x;
            v.position.y += output.y;
            v.color.r *= intensity;
            v.color.g *= intensity;
            v.color.b *= intensity;
        }
        check(SDL_RenderGeometry(
            device, accentTexture, vertices.data(), int(vertices.size()), indices.data(), int(indices.size())));
    }
}

void SdlMapTarget::drawFighter(SpriteDraw& actor, SDL_Color tint, uint8_t alpha)
{
    // The host orders the combatants. Paint the pose's contact shadow
    // before compositing the silhouette against the current map depth.
    if (!contacts || !texture || !actor.hd.image) return;
    const auto& hd = actor.hd;
    const int k = actor.blockScale;
    if (k <= 0 || hd.scale <= 0) throw Error(ErrorCode::InvalidArgument, "Fighter or depth scale");
    const SDL_Rect bounds{ 0, 0, texture->w, texture->h };
    SDL_Rect area{ (actor.x - hd.x) * k, (actor.y - hd.y) * k, hd.source.w * k / hd.scale, hd.source.h * k / hd.scale };
    const auto box = contacts->gpuBattleContacts(lighting).fighterBounds;
    if (box.w && box.h)
    {
        SDL_Rect shadow{ box.x * k, box.y * k, box.w * k, box.h * k };
        SDL_GetRectUnion(&area, &shadow, &area);
    }
    SDL_Rect clip;
    if (SDL_GetRectIntersection(&area, &bounds, &clip))
    {
        if (!actors || actors->w != texture->w || actors->h != texture->h)
        {
            actors = SDL_CreateSurface(texture->w, texture->h, SDL_PIXELFORMAT_ARGB8888);
            check(actors.get());
        }
        if (!overlay || overlay->w < clip.w || overlay->h < clip.h)
        {
            int w = std::max(clip.w, overlay ? overlay->w : 256);
            int h = std::max(clip.h, overlay ? overlay->h : 256);
            overlay = SDL_CreateTexture(device, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
            check(overlay.get());
            check(SDL_SetTextureBlendMode(overlay, SDL_BLENDMODE_BLEND));
        }
        check(SDL_FillSurfaceRect(actors, &clip, 0));
        contacts->paintContacts(actors, float(k), float(k), lighting, clip, Environment::ContactPass::Shadows);
        actor.clip = { 0, 0, texture->w / k, texture->h / k };
        executeSprite(actor, actors, float(k), float(k), true);
        auto start = static_cast<const uint8_t*>(actors->pixels) + clip.y * actors->pitch + clip.x * 4;
        SDL_Rect region{ 0, 0, clip.w, clip.h };
        check(stats.update(overlay, &region, start, actors->pitch));
        check(SDL_SetTextureColorMod(overlay, tint.r, tint.g, tint.b));
        check(SDL_SetTextureAlphaMod(overlay, alpha));
        const float sx = output.w / texture->w, sy = output.h / texture->h;
        SDL_FRect src{ 0, 0, float(clip.w), float(clip.h) };
        SDL_FRect dst{ output.x + clip.x * sx, output.y + clip.y * sy, clip.w * sx, clip.h * sy };
        check(SDL_RenderTexture(device, overlay, &src, &dst));
    }
    contacts->clearFighters();
}

void SdlMapTarget::submit(const PageView& frame)
{
    auto [page, view, patch, source, destination, revision, sky, patchRevision, rain, lights, lightView, cave] = frame;
    if (!page || view.w <= 0 || view.h <= 0 || view.x < 0 || view.y < 0 || view.x > page->w - view.w
        || view.y > page->h - view.h)
        throw Error(ErrorCode::InvalidArgument, "Invalid map viewport");
    if (output.w == 0 && output.h == 0)
    {
        int w, h;
        check(SDL_GetCurrentRenderOutputSize(device, &w, &h));
        output = { 0, 0, float(w), float(h) };
    }
    auto renderer = device;
    if (lights && !triedNightBlend)
    {
        nightTexture = makeLightTexture(renderer, true, stats);
        triedNightBlend = true;
    }
    if (!texture || texture->w != view.w || texture->h != view.h)
    {
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, view.w, view.h);
        check(texture.get());
        check(SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE));
        check(SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR));
        pageId = 0;
    }

    // Merge the exact patch before filtering to avoid a seam on fractional
    // display sizes. Stationary maps need no uploads between lighting ticks.
    if (!revision || revision != pageId || patchRevision != actorId || !SDL_RectsEqual(&view, &previous))
    {
        const SDL_Rect bounds{ 0, 0, view.w, view.h };
        const bool softwareLights = lights && !nightTexture;
        SDL_Rect area = bounds, current{ };
        if (patch && source.w > 0 && source.h > 0)
        {
            const SDL_Rect actor{ destination.x, destination.y, source.w, source.h };
            SDL_GetRectIntersection(&bounds, &actor, &current);
        }
        // Restore the previous actor as well as drawing the new one. CPU
        // lamps need the full viewport for their world-to-screen transform.
        if (revision && revision == pageId && SDL_RectsEqual(&view, &previous) && !softwareLights)
        {
            SDL_Rect dirty{ };
            if (SDL_GetRectUnion(&previousActor, &current, &dirty) && !SDL_RectEmpty(&dirty)) area = dirty;
        }

        // A texture lock is write-only. Fill every pixel in the locked
        // rectangle directly from the page before applying the actor.
        SDL_Surface* surface = nullptr;
        check(SDL_LockTextureToSurface(texture, &area, &surface));
        ResourceHandle<SDL_Texture, SDL_UnlockTexture> lock;
        lock = texture.get();
        pageId = 0;    // Retry the full viewport if a blit fails after locking.
        const SDL_Rect crop{ view.x + area.x, view.y + area.y, area.w, area.h };
        check(SDL_BlitSurface(page, &crop, surface, nullptr));
        if (!SDL_RectEmpty(&current))
        {
            destination.x -= area.x;
            destination.y -= area.y;
            check(SDL_BlitSurface(patch, &source, surface, &destination));
        }
        if (softwareLights) lights->paint(surface, lightView);
        stats.uploaded(area.w, area.h);
        previousActor = current;
        previous = view;
        pageId = revision;
        actorId = patchRevision;
    }
    check(SDL_RenderTexture(renderer, texture, nullptr, &output));

    // These layers animate independently of the resident terrain. Their
    // geometry already accounts for shelter, windows and the player cutout.
    const int w = int(output.w), h = int(output.h);
    auto draw = [&](SDL_Texture* image, SDL_BlendMode blend)
    {
        if (indices.empty()) { return; }
        for (auto& v : vertices)
        {
            v.position.x += output.x;
            v.position.y += output.y;
        }
        SDL_BlendMode old;
        check(SDL_GetRenderDrawBlendMode(renderer, &old));
        check(SDL_SetRenderDrawBlendMode(renderer, blend));
        bool ok = SDL_RenderGeometry(
            renderer, image, vertices.data(), int(vertices.size()), indices.data(), int(indices.size()));
        SDL_SetRenderDrawBlendMode(renderer, old);
        check(ok);
    };
    if (lights && nightTexture)
    {
        lights->geometry(lightView, w, h, 255, vertices, indices);
        draw(nightTexture, SDL_BLENDMODE_BLEND);
    }
    if (cave && cave->field)
    {
        cave->geometry(w, h, 255, vertices, indices);
        draw(nullptr, SDL_BLENDMODE_ADD);
    }
    if (rain && rain->terrain)
    {
        if (!rainTexture) { rainTexture = RainLayer::createTexture(renderer); }
        check(rainTexture.get());
        rain->geometry(w, h, 255, vertices, indices);
        draw(rainTexture, SDL_BLENDMODE_BLEND);
    }
    check(drawHorizon(renderer, sky, output));
}
}
