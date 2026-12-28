// Renders the pictures of the interface: a path tracer on the graphics card, whose scenes are
// described in Studio.hlsl. Everything is drawn here, from the wood of the wall to the lettering of
// the panels: no photograph and no third-party model.
//
//   silverland_studio <scene> <output folder> [samples] [scale]
#include "SceneLayout.h"

#include <Windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

void check(HRESULT result, const char* what) {
    if (FAILED(result))
        throw std::runtime_error(std::string(what) + " failed");
}

/// A picture in memory, 4 floats per pixel.
struct Picture {
    int width = 0;
    int height = 0;
    std::vector<float> pixels;
};

// ---------------------------------------------------------------------------------------------
// Lettering, printed with GDI into a mask that the shader reads as ink.

struct Label {
    float x, y; // points; the centre, or the left end
    float size; // points
    const wchar_t* text;
    int weight = FW_SEMIBOLD;
    bool isLeft = false;
    const wchar_t* font = L"Bahnschrift";
    float degrees = 0; // clockwise
};

struct Mask {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> values;
};

using Drawing = std::function<void(HDC, float)>;

Mask print(int width, int height, float scale, const std::vector<Label>& labels,
           const Drawing& draw = {}) {
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    const HDC context = CreateCompatibleDC(nullptr);
    const HBITMAP bitmap = CreateDIBSection(context, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (context == nullptr || bitmap == nullptr || bits == nullptr)
        throw std::runtime_error("GDI failed");
    const HGDIOBJ former = SelectObject(context, bitmap);
    SetBkMode(context, TRANSPARENT);
    SetTextColor(context, RGB(255, 255, 255));

    for (const Label& label : labels) {
        const HFONT font = CreateFontW(
            -static_cast<int>(std::lround(label.size * scale)), 0,
            static_cast<int>(-10 * label.degrees), static_cast<int>(-10 * label.degrees),
            label.weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH, label.font);
        const HGDIOBJ formerFont = SelectObject(context, font);
        SetTextAlign(context, (label.isLeft ? TA_LEFT : TA_CENTER) | TA_BASELINE);
        SetTextCharacterExtra(context, static_cast<int>(std::lround(0.06f * label.size * scale)));
        // From the middle of the letters down to their baseline.
        const float angle = label.degrees * std::numbers::pi_v<float> / 180;
        const float down = 0.36f * label.size;
        TextOutW(context, static_cast<int>(std::lround((label.x - down * std::sin(angle)) * scale)),
                 static_cast<int>(std::lround((label.y + down * std::cos(angle)) * scale)),
                 label.text, static_cast<int>(wcslen(label.text)));
        SelectObject(context, formerFont);
        DeleteObject(font);
    }
    if (draw)
        draw(context, scale);
    GdiFlush();

    Mask mask{width, height, {}};
    mask.values.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    const auto* source = static_cast<const std::uint8_t*>(bits);
    for (std::size_t i = 0; i < mask.values.size(); ++i)
        mask.values[i] = source[4 * i + 1];
    SelectObject(context, former);
    DeleteObject(bitmap);
    DeleteDC(context);
    return mask;
}

/// The distance to the edge of the letters, in points, negative inside: a raised logo needs it.
std::vector<float> distanceField(const Mask& mask, float scale, int reach) {
    std::vector<float> result(mask.values.size());
    const auto isInside = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < mask.width && y < mask.height &&
               mask.values[static_cast<std::size_t>(y) * static_cast<std::size_t>(mask.width) +
                           static_cast<std::size_t>(x)] > 127;
    };
    for (int y = 0; y < mask.height; ++y)
        for (int x = 0; x < mask.width; ++x) {
            const bool inside = isInside(x, y);
            int nearest = reach * reach;
            for (int dy = -reach; dy <= reach; ++dy)
                for (int dx = -reach; dx <= reach; ++dx)
                    if (const int distance = dx * dx + dy * dy;
                        distance < nearest && isInside(x + dx, y + dy) != inside)
                        nearest = distance;
            const float distance = std::sqrt(static_cast<float>(nearest)) / scale;
            result[static_cast<std::size_t>(y) * static_cast<std::size_t>(mask.width) +
                   static_cast<std::size_t>(x)] = inside ? -distance : distance;
        }
    return result;
}

void line(HDC context, float scale, float x1, float y1, float x2, float y2, float thickness) {
    const HPEN pen =
        CreatePen(PS_SOLID, std::max(1, static_cast<int>(thickness * scale)), RGB(255, 255, 255));
    const HGDIOBJ former = SelectObject(context, pen);
    MoveToEx(context, static_cast<int>(x1 * scale), static_cast<int>(y1 * scale), nullptr);
    LineTo(context, static_cast<int>(x2 * scale), static_cast<int>(y2 * scale));
    SelectObject(context, former);
    DeleteObject(pen);
}

void dot(HDC context, float scale, float x, float y, float radius) {
    const HGDIOBJ formerBrush = SelectObject(context, GetStockObject(WHITE_BRUSH));
    const HGDIOBJ formerPen = SelectObject(context, GetStockObject(NULL_PEN));
    Ellipse(context, static_cast<int>((x - radius) * scale), static_cast<int>((y - radius) * scale),
            static_cast<int>((x + radius) * scale) + 1, static_cast<int>((y + radius) * scale) + 1);
    SelectObject(context, formerBrush);
    SelectObject(context, formerPen);
}

/// A knob turns from -135 to +135 degrees. Its marks, eleven dots around it.
void scaleMarks(HDC context, float scale, float x, float y, float radius, float size) {
    for (int i = 0; i <= 10; ++i) {
        const float angle =
            (-135.0f + 27.0f * static_cast<float>(i)) * std::numbers::pi_v<float> / 180;
        dot(context, scale, x + radius * std::sin(angle), y - radius * std::cos(angle),
            i % 5 == 0 ? 1.35f * size : size);
    }
}

std::vector<Label> ampLabels() {
    using namespace scene::amp;
    std::vector<Label> labels;
    constexpr std::array<const wchar_t*, 6> names{L"TREBLE",  L"MIDDLE", L"BASS",
                                                  L"CONTOUR", L"GAIN",   L"MASTER"};
    for (std::size_t i = 0; i < names.size(); ++i)
        labels.push_back({knobX[i], knobY - 44, 10.0f, names[i]});
    constexpr std::array<const wchar_t*, 3> switches{L"BRIGHT", L"MID", L"DEEP"};
    for (std::size_t i = 0; i < switches.size(); ++i)
        labels.push_back({switchX[i], switchY - 18, 8.5f, switches[i]});
    labels.push_back({dirty.x, dirty.y - 29, 10.0f, L"DIRTY"});
    labels.push_back({standby.x, standby.y - 29, 8.5f, L"PLAY"});
    labels.push_back({standby.x, standby.y + 30, 8.5f, L"STANDBY"});
    labels.push_back({jack.x, jack.y - 29, 10.0f, L"INPUT"});
    labels.push_back({876, 324, 14.5f, L"SILVERLAND", FW_BOLD});
    labels.push_back({876, 341, 7.5f, L"FIFTY  WATT  HEAD"});
    return labels;
}

void drawAmpMarks(HDC context, float scale) {
    using namespace scene::amp;
    for (const float x : knobX)
        scaleMarks(context, scale, x, knobY, knobRadius + 6.5f, 1.15f);
}

/// A word along a circle, one letter at a time. `middle` in degrees from the top, clockwise; a
/// smile runs the other way, along the bottom.
void bend(std::vector<Label>& labels, scene::Point centre, float radius, float middle, float step,
          float size, const std::vector<const wchar_t*>& letters, bool isSmile) {
    for (std::size_t i = 0; i < letters.size(); ++i) {
        const float place =
            (static_cast<float>(i) - static_cast<float>(letters.size() - 1) / 2) * step;
        const float degrees = middle + (isSmile ? -place : place);
        const float angle = degrees * std::numbers::pi_v<float> / 180;
        labels.push_back({centre.x + radius * std::sin(angle), centre.y - radius * std::cos(angle),
                          size, letters[i], FW_BOLD, false, L"Bahnschrift",
                          isSmile ? degrees - 180 : degrees});
    }
}

std::vector<Label> pedalLabels() {
    using namespace scene::pedals;
    std::vector<Label> labels;
    const auto under = [&](scene::Point knob, float down, float size, const wchar_t* text) {
        labels.push_back({knob.x, knob.y + down, size, text, FW_BOLD});
    };
    under(compressorKnobs[0], 31, 8.5f, L"output");
    under(compressorKnobs[1], 31, 8.5f, L"sensitivity");
    labels.push_back({compressorFoot.x, 424, 21.0f, L"red comp", FW_BOLD, false, L"Segoe Script"});

    constexpr std::array<const wchar_t*, 4> drive{L"DRIVE", L"ACCENT", L"TONE", L"LEVEL"};
    for (std::size_t i = 0; i < drive.size(); ++i)
        under(overdriveKnobs[i], 35, 10.5f, drive[i]);
    labels.push_back({overdriveSwitch.x - 33, overdriveSwitch.y, 9.5f, L"JAZZ", FW_BOLD});
    labels.push_back({overdriveSwitch.x + 35, overdriveSwitch.y, 9.5f, L"ROCK", FW_BOLD});
    labels.push_back(
        {427, overdriveSwitch.y, 13.0f, L"SILVER LAKE", FW_BLACK, false, L"Arial Narrow"});

    under(fuzzKnobs[0], -43, 10.0f, L"VOLUME");
    under(fuzzKnobs[1], -43, 10.0f, L"FUZZ");
    bend(labels, fuzz, 118, 180, 13.5f, 27.0f,
         {L"R", L"O", L"U", L"N", L"D", L" ", L"F", L"U", L"Z", L"Z"}, true);
    bend(labels, fuzz, 126, 0, 6.2f, 10.0f,
         {L"S", L"I", L"L", L"V", L"E", L"R", L"L", L"A", L"N", L"D"}, false);

    under(chorusKnobs[0], 31, 9.0f, L"RATE");
    under(chorusKnobs[1], 31, 9.0f, L"DEPTH");
    labels.push_back({985, 388, 20.0f, L"Chorus", FW_BOLD, false, L"Bahnschrift"});
    return labels;
}

void drawPedalMarks(HDC context, float scale) {
    using namespace scene::pedals;
    // The black frame around the controls of the overdrive.
    const float left = overdrive[0] + 9, right = overdrive[2] - 9;
    const float top = overdrive[1] + 9, bottom = 450;
    line(context, scale, left + 5, top, right - 5, top, 1.3f);
    line(context, scale, left + 5, bottom, right - 5, bottom, 1.3f);
    line(context, scale, left, top + 5, left, bottom - 5, 1.3f);
    line(context, scale, right, top + 5, right, bottom - 5, 1.3f);
    for (const auto& [x, y, turnX, turnY] :
         {std::array{left, top, 1.0f, 1.0f}, std::array{right, top, -1.0f, 1.0f},
          std::array{left, bottom, 1.0f, -1.0f}, std::array{right, bottom, -1.0f, -1.0f}})
        for (int i = 0; i < 6; ++i) {
            const auto at = [&](int k) {
                const float angle = static_cast<float>(k) / 6 * std::numbers::pi_v<float> / 2;
                return scene::Point{x + turnX * 5 * (1 - std::sin(angle)),
                                    y + turnY * 5 * (1 - std::cos(angle))};
            };
            line(context, scale, at(i).x, at(i).y, at(i + 1).x, at(i + 1).y, 1.3f);
        }
    // A thin line under the knobs of the chorus, and marks around them.
    for (const scene::Point knob : chorusKnobs)
        for (int i = 0; i <= 10; ++i) {
            const float angle =
                (-135.0f + 27.0f * static_cast<float>(i)) * std::numbers::pi_v<float> / 180;
            dot(context, scale, knob.x + 25.5f * std::sin(angle), knob.y - 25.5f * std::cos(angle),
                0.9f);
        }
}

std::vector<Label> rackLabels() {
    using namespace scene::rack;
    std::vector<Label> labels;
    constexpr std::array<const wchar_t*, 8> knobs{L"TIME",  L"FEEDBACK", L"MOD",    L"MIX",
                                                  L"DRIVE", L"BASS",     L"TREBLE", L"WIDTH"};
    for (std::size_t i = 0; i < knobs.size(); ++i)
        labels.push_back({echoKnobX[i % 4], echoKnobY[i / 4] + 43, 10.5f, knobs[i], FW_BOLD});
    labels.push_back({echoMode.x, echoMode.y + 66, 10.5f, L"MODE", FW_BOLD});
    labels.push_back({echoMode.x - 62, echoMode.y - 42, 9.5f, L"SIMPLE", FW_BOLD});
    labels.push_back({echoMode.x, echoMode.y - 66, 9.5f, L"2 T\u00caTES", FW_BOLD});
    labels.push_back({echoMode.x + 66, echoMode.y - 42, 9.5f, L"PING-PONG", FW_BOLD});
    labels.push_back({echoSync.x - 38, echoSync.y, 9.5f, L"LIBRE", FW_BOLD});
    labels.push_back({echoSync.x + 42, echoSync.y, 9.5f, L"TEMPO", FW_BOLD});
    labels.push_back({echoTap.x, echoTap.y + 38, 10.5f, L"TAP", FW_BOLD});
    labels.push_back({echoPower.x, echoPower.y + 38, 10.5f, L"POWER", FW_BOLD});

    labels.push_back({reverbMode.x - 62, reverbMode.y + 34, 8.5f, L"ROOM"});
    labels.push_back({reverbMode.x - 64, reverbMode.y - 42, 8.5f, L"PLATE"});
    labels.push_back({reverbMode.x, reverbMode.y - 66, 8.5f, L"HALL"});
    labels.push_back({reverbMode.x + 71, reverbMode.y - 42, 8.5f, L"SHIMMER"});
    labels.push_back({reverbMode.x + 66, reverbMode.y + 34, 8.5f, L"SPRING"});
    constexpr std::array<const wchar_t*, 5> faders{L"PRE-DELAY", L"DECAY", L"LOW CUT", L"HIGH CUT",
                                                   L"MIX"};
    for (std::size_t i = 0; i < faders.size(); ++i)
        labels.push_back({faderX[i], faderBottom + 22, 9.0f, faders[i]});
    labels.push_back({reverbPower.x, reverbPower.y + 38, 9.5f, L"POWER"});

    constexpr std::array<const wchar_t*, 4> echo{L"E", L"C", L"H", L"O"};
    for (std::size_t i = 0; i < echo.size(); ++i)
        labels.push_back({103, 222 + 62 * static_cast<float>(i), 34.0f, echo[i], FW_LIGHT});
    constexpr std::array<const wchar_t*, 6> reverb{L"R", L"E", L"V", L"E", L"R", L"B"};
    for (std::size_t i = 0; i < reverb.size(); ++i)
        labels.push_back({103, 522 + 25 * static_cast<float>(i), 17.0f, reverb[i], FW_LIGHT});
    return labels;
}

void drawRackMarks(HDC context, float scale) {
    using namespace scene::rack;
    for (const float x : echoKnobX)
        for (const float y : echoKnobY)
            scaleMarks(context, scale, x, y, smallKnobRadius + 7, 1.1f);
    const auto arc = [&](scene::Point centre, float from, float to, int count) {
        for (int i = 0; i < count; ++i) {
            const float degrees =
                from + (to - from) * static_cast<float>(i) / static_cast<float>(count - 1);
            const float angle = degrees * std::numbers::pi_v<float> / 180;
            dot(context, scale, centre.x + (selectorRadius + 8) * std::sin(angle),
                centre.y - (selectorRadius + 8) * std::cos(angle), 2.0f);
        }
    };
    arc(echoMode, -50, 50, 3);
    arc(reverbMode, -reverbModeSpread, reverbModeSpread, 5);
    for (const float x : faderX)
        for (int i = 0; i <= 10; ++i) {
            const float y = faderTop + (faderBottom - faderTop) * static_cast<float>(i) / 10;
            const float reach = i % 5 == 0 ? 25.0f : 21.0f;
            line(context, scale, x - reach, y, x - 13, y, 0.9f);
            line(context, scale, x + 13, y, x + reach, y, 0.9f);
        }
}

// ---------------------------------------------------------------------------------------------
// The graphics card.

struct Constants {
    std::uint32_t width, height, sample, isLit;
    float pointsPerPixel, padding[3];
};

class Renderer {
public:
    Renderer() {
        check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                D3D11_SDK_VERSION, &m_device, nullptr, &m_context),
              "D3D11CreateDevice");
    }

    ComPtr<ID3D11ShaderResourceView> upload(const void* data, int width, int height,
                                            DXGI_FORMAT format, UINT bytesPerPixel) {
        D3D11_TEXTURE2D_DESC description{};
        description.Width = static_cast<UINT>(width);
        description.Height = static_cast<UINT>(height);
        description.MipLevels = 1;
        description.ArraySize = 1;
        description.Format = format;
        description.SampleDesc.Count = 1;
        description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        const D3D11_SUBRESOURCE_DATA content{data, static_cast<UINT>(width) * bytesPerPixel, 0};
        ComPtr<ID3D11Texture2D> texture;
        check(m_device->CreateTexture2D(&description, &content, &texture), "CreateTexture2D");
        ComPtr<ID3D11ShaderResourceView> view;
        check(m_device->CreateShaderResourceView(texture.Get(), nullptr, &view), "view");
        return view;
    }

    Picture render(const char* scene, int width, int height, int samples, bool isLit,
                   ID3D11ShaderResourceView* ink, ID3D11ShaderResourceView* logo,
                   float pointsPerPixel) {
        // The compilation takes longer than anything else, and the lamps are not part of it.
        auto& shader = m_shaders[scene];
        if (shader == nullptr)
            shader = compile(scene);

        D3D11_TEXTURE2D_DESC description{};
        description.Width = static_cast<UINT>(width);
        description.Height = static_cast<UINT>(height);
        description.MipLevels = 1;
        description.ArraySize = 1;
        description.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        description.SampleDesc.Count = 1;
        description.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
        ComPtr<ID3D11Texture2D> texture;
        check(m_device->CreateTexture2D(&description, nullptr, &texture), "accumulation");
        // The sum of the samples. A typed 32-bit float cannot be read back in a shader of this
        // level, so each pass goes to its own buffer.
        D3D11_BUFFER_DESC bufferDescription{};
        bufferDescription.ByteWidth = static_cast<UINT>(width * height) * 16;
        bufferDescription.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
        bufferDescription.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        bufferDescription.StructureByteStride = 16;
        ComPtr<ID3D11Buffer> sum;
        check(m_device->CreateBuffer(&bufferDescription, nullptr, &sum), "sum");
        ComPtr<ID3D11UnorderedAccessView> sumView;
        check(m_device->CreateUnorderedAccessView(sum.Get(), nullptr, &sumView), "sum view");
        const UINT zeros[4]{};
        m_context->ClearUnorderedAccessViewUint(sumView.Get(), zeros);

        D3D11_BUFFER_DESC constantDescription{};
        constantDescription.ByteWidth = sizeof(Constants);
        constantDescription.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        ComPtr<ID3D11Buffer> constants;
        check(m_device->CreateBuffer(&constantDescription, nullptr, &constants), "constants");

        D3D11_SAMPLER_DESC samplerDescription{};
        samplerDescription.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        samplerDescription.AddressU = samplerDescription.AddressV = samplerDescription.AddressW =
            D3D11_TEXTURE_ADDRESS_CLAMP;
        ComPtr<ID3D11SamplerState> sampler;
        check(m_device->CreateSamplerState(&samplerDescription, &sampler), "sampler");

        ID3D11ShaderResourceView* const resources[]{ink, logo};
        m_context->CSSetShader(shader.Get(), nullptr, 0);
        m_context->CSSetUnorderedAccessViews(0, 1, sumView.GetAddressOf(), nullptr);
        m_context->CSSetConstantBuffers(0, 1, constants.GetAddressOf());
        m_context->CSSetShaderResources(0, 2, resources);
        m_context->CSSetSamplers(0, 1, sampler.GetAddressOf());

        ComPtr<ID3D11Query> query;
        const D3D11_QUERY_DESC queryDescription{D3D11_QUERY_EVENT, 0};
        check(m_device->CreateQuery(&queryDescription, &query), "query");
        for (int sample = 0; sample < samples; ++sample) {
            const Constants values{static_cast<std::uint32_t>(width),
                                   static_cast<std::uint32_t>(height),
                                   static_cast<std::uint32_t>(sample),
                                   isLit ? 1u : 0u,
                                   pointsPerPixel,
                                   {}};
            m_context->UpdateSubresource(constants.Get(), 0, nullptr, &values, 0, 0);
            m_context->Dispatch(static_cast<UINT>((width + 7) / 8),
                                static_cast<UINT>((height + 7) / 8), 1);
            // One pass at a time, or Windows would take the card for frozen.
            m_context->End(query.Get());
            BOOL isDone = FALSE;
            while (m_context->GetData(query.Get(), &isDone, sizeof(isDone), 0) == S_FALSE)
                Sleep(0);
        }

        bufferDescription.Usage = D3D11_USAGE_STAGING;
        bufferDescription.BindFlags = 0;
        bufferDescription.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Buffer> readable;
        check(m_device->CreateBuffer(&bufferDescription, nullptr, &readable), "staging");
        m_context->CopyResource(readable.Get(), sum.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check(m_context->Map(readable.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Map");
        Picture picture{width, height, {}};
        const auto* values = static_cast<const float*>(mapped.pData);
        picture.pixels.assign(values, values + static_cast<std::size_t>(width) *
                                                   static_cast<std::size_t>(height) * 4);
        m_context->Unmap(readable.Get(), 0);
        for (float& value : picture.pixels)
            value /= static_cast<float>(samples);
        return picture;
    }

private:
    ComPtr<ID3D11ComputeShader> compile(const char* scene) {
        // The numbers of SceneLayout.h, so that the pictures and the controls cannot disagree.
        std::vector<std::pair<std::string, std::string>> definitions;
        const auto define = [&](const char* name, float value) {
            std::ostringstream text;
            text << std::fixed << value;
            definitions.emplace_back(name, text.str());
        };
        const auto defineAll = [&](const char* name, const auto& values) {
            std::ostringstream text;
            text << std::fixed;
            for (std::size_t i = 0; i < values.size(); ++i)
                text << (i == 0 ? "" : ",") << values[i];
            definitions.emplace_back(name, text.str());
        };
        const auto definePoint = [&](const char* name, scene::Point point) {
            std::ostringstream text;
            text << std::fixed << "float2(" << point.x << "," << point.y << ")";
            definitions.emplace_back(name, text.str());
        };
        definitions.emplace_back(scene, "1");
        const auto definePoints = [&](const char* name, const auto& points) {
            std::ostringstream text;
            text << std::fixed;
            for (std::size_t i = 0; i < points.size(); ++i)
                text << (i == 0 ? "" : ",") << "float2(" << points[i].x << "," << points[i].y
                     << ")";
            definitions.emplace_back(name, text.str());
        };
        defineAll("COMPRESSOR", scene::pedals::compressor);
        definePoints("COMPRESSOR_KNOBS", scene::pedals::compressorKnobs);
        define("COMPRESSOR_KNOB_RADIUS", scene::pedals::compressorKnobRadius);
        definePoint("COMPRESSOR_LED", scene::pedals::compressorLed);
        definePoint("COMPRESSOR_FOOT", scene::pedals::compressorFoot);
        defineAll("OVERDRIVE", scene::pedals::overdrive);
        definePoints("OVERDRIVE_KNOBS", scene::pedals::overdriveKnobs);
        define("OVERDRIVE_KNOB_RADIUS", scene::pedals::overdriveKnobRadius);
        definePoint("OVERDRIVE_SWITCH", scene::pedals::overdriveSwitch);
        definePoint("OVERDRIVE_LED", scene::pedals::overdriveLed);
        definePoint("OVERDRIVE_FOOT", scene::pedals::overdriveFoot);
        definePoint("FUZZ", scene::pedals::fuzz);
        define("FUZZ_RADIUS", scene::pedals::fuzzRadius);
        definePoints("FUZZ_KNOBS", scene::pedals::fuzzKnobs);
        define("FUZZ_KNOB_RADIUS", scene::pedals::fuzzKnobRadius);
        definePoint("FUZZ_LED", scene::pedals::fuzzLed);
        definePoint("FUZZ_FOOT", scene::pedals::fuzzFoot);
        defineAll("CHORUS", scene::pedals::chorus);
        definePoints("CHORUS_KNOBS", scene::pedals::chorusKnobs);
        define("CHORUS_KNOB_RADIUS", scene::pedals::chorusKnobRadius);
        definePoint("CHORUS_LED", scene::pedals::chorusLed);
        defineAll("CHORUS_FOOT", scene::pedals::chorusFoot);
        define("KNOB_RADIUS", scene::amp::knobRadius);
        define("KNOB_Y", scene::amp::knobY);
        defineAll("KNOB_X", scene::amp::knobX);
        define("SWITCH_Y", scene::amp::switchY);
        defineAll("SWITCH_X", scene::amp::switchX);
        definePoint("DIRTY", scene::amp::dirty);
        definePoint("STANDBY", scene::amp::standby);
        definePoint("LAMP", scene::amp::lamp);
        definePoint("JACK", scene::amp::jack);
        definePoint("SPEAKER", scene::cab::speaker);
        define("CONE_RADIUS", scene::cab::coneRadius);
        define("SMALL_KNOB_RADIUS", scene::rack::smallKnobRadius);
        defineAll("ECHO_KNOB_X", scene::rack::echoKnobX);
        defineAll("ECHO_KNOB_Y", scene::rack::echoKnobY);
        definePoint("ECHO_MODE", scene::rack::echoMode);
        define("SELECTOR_RADIUS", scene::rack::selectorRadius);
        definePoint("ECHO_SYNC", scene::rack::echoSync);
        definePoint("ECHO_TAP", scene::rack::echoTap);
        definePoint("ECHO_POWER", scene::rack::echoPower);
        define("BUTTON_HALF", scene::rack::buttonHalf);
        defineAll("VU_METER", scene::rack::vuMeter);
        defineAll("ECHO_DISPLAY", scene::rack::echoDisplay);
        definePoint("REVERB_MODE", scene::rack::reverbMode);
        defineAll("FADER_X", scene::rack::faderX);
        define("FADER_TOP", scene::rack::faderTop);
        define("FADER_BOTTOM", scene::rack::faderBottom);
        definePoint("REVERB_POWER", scene::rack::reverbPower);
        defineAll("REVERB_DISPLAY", scene::rack::reverbDisplay);

        std::vector<D3D_SHADER_MACRO> macros;
        for (const auto& [name, value] : definitions)
            macros.push_back({name.c_str(), value.c_str()});
        macros.push_back({nullptr, nullptr});

        ComPtr<ID3DBlob> code;
        ComPtr<ID3DBlob> errors;
        const HRESULT result =
            D3DCompileFromFile(SHADER_FILE, macros.data(), D3D_COMPILE_STANDARD_FILE_INCLUDE,
                               "main", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL2, 0, &code, &errors);
        if (FAILED(result))
            throw std::runtime_error(errors ? static_cast<const char*>(errors->GetBufferPointer())
                                            : "the shader was not found");
        ComPtr<ID3D11ComputeShader> shader;
        check(m_device->CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(),
                                            nullptr, &shader),
              "CreateComputeShader");
        return shader;
    }

    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_context;
    std::map<std::string, ComPtr<ID3D11ComputeShader>> m_shaders;
};

// ---------------------------------------------------------------------------------------------
// From light to a picture file.

/// A film curve: deep shadows, soft highlights (the ACES curve as fitted by Narkowicz).
float develop(float light) {
    const float x = std::max(light, 0.0f) * 0.92f;
    const float value = x * (2.51f * x + 0.03f) / (x * (2.43f * x + 0.59f) + 0.14f);
    return std::pow(std::clamp(value, 0.0f, 1.0f), 1 / 2.2f);
}

/// Bright points bleed a little on their surroundings, as in a lens.
void addBloom(Picture& picture, float strength, int radius) {
    const auto index = [&](int x, int y) {
        return 4 * (static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width) +
                    static_cast<std::size_t>(x));
    };
    std::vector<float> bright(picture.pixels.size());
    for (std::size_t i = 0; i < bright.size(); i += 4)
        for (std::size_t c = 0; c < 3; ++c)
            bright[i + c] = std::min(std::max(picture.pixels[i + c] - 0.8f, 0.0f), 6.0f);
    std::vector<float> other(bright.size());
    // Three box blurs are close enough to a Gaussian.
    for (int pass = 0; pass < 3; ++pass) {
        for (const bool isHorizontal : {true, false}) {
            const int outer = isHorizontal ? picture.height : picture.width;
            const int inner = isHorizontal ? picture.width : picture.height;
            for (int a = 0; a < outer; ++a)
                for (std::size_t c = 0; c < 3; ++c) {
                    const auto at = [&](int b) {
                        b = std::clamp(b, 0, inner - 1);
                        return (isHorizontal ? index(b, a) : index(a, b)) + c;
                    };
                    float sum = 0.0f;
                    for (int b = -radius; b <= radius; ++b)
                        sum += bright[at(b)];
                    for (int b = 0; b < inner; ++b) {
                        other[at(b)] = sum / static_cast<float>(2 * radius + 1);
                        sum += bright[at(b + radius + 1)] - bright[at(b - radius)];
                    }
                }
            std::swap(bright, other);
        }
    }
    for (std::size_t i = 0; i < bright.size(); i += 4)
        for (std::size_t c = 0; c < 3; ++c)
            picture.pixels[i + c] += strength * bright[i + c];
}

void save(const Picture& picture, const std::wstring& path, bool isJpeg) {
    std::vector<std::uint8_t> bytes(picture.pixels.size());
    for (std::size_t i = 0; i < bytes.size(); i += 4) {
        const float alpha = std::clamp(picture.pixels[i + 3], 0.0f, 1.0f);
        for (std::size_t c = 0; c < 3; ++c) {
            // The colours of a cut-out were summed over what it covers only.
            const float light =
                isJpeg || alpha < 0.001f ? picture.pixels[i + c] : picture.pixels[i + c] / alpha;
            bytes[i + 2 - c] = static_cast<std::uint8_t>(std::lround(255 * develop(light)));
        }
        bytes[i + 3] = static_cast<std::uint8_t>(std::lround(255 * alpha));
    }

    ComPtr<IWICImagingFactory> factory;
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                           IID_PPV_ARGS(&factory)),
          "WIC");
    ComPtr<IWICStream> stream;
    check(factory->CreateStream(&stream), "stream");
    check(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE), "opening the output file");
    ComPtr<IWICBitmapEncoder> encoder;
    check(factory->CreateEncoder(isJpeg ? GUID_ContainerFormatJpeg : GUID_ContainerFormatPng,
                                 nullptr, &encoder),
          "encoder");
    check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "encoder");
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> options;
    check(encoder->CreateNewFrame(&frame, &options), "frame");
    if (isJpeg) {
        PROPBAG2 name{};
        name.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
        VARIANT quality{};
        quality.vt = VT_R4;
        quality.fltVal = 0.92f;
        check(options->Write(1, &name, &quality), "quality");
    }
    check(frame->Initialize(options.Get()), "frame");
    check(frame->SetSize(static_cast<UINT>(picture.width), static_cast<UINT>(picture.height)),
          "size");

    ComPtr<IWICBitmap> bitmap;
    check(factory->CreateBitmapFromMemory(
              static_cast<UINT>(picture.width), static_cast<UINT>(picture.height),
              GUID_WICPixelFormat32bppBGRA, static_cast<UINT>(4 * picture.width),
              static_cast<UINT>(bytes.size()), bytes.data(), &bitmap),
          "bitmap");
    WICPixelFormatGUID format = isJpeg ? GUID_WICPixelFormat24bppBGR : GUID_WICPixelFormat32bppBGRA;
    check(frame->SetPixelFormat(&format), "format");
    ComPtr<IWICBitmapSource> converted;
    check(WICConvertBitmapSource(format, bitmap.Get(), &converted), "conversion");
    check(frame->WriteSource(converted.Get(), nullptr), "pixels");
    check(frame->Commit(), "commit");
    check(encoder->Commit(), "commit");
}

struct Shot {
    const char* scene;
    const wchar_t* file;
    int width, height; // points
    bool isLit;
    bool isCutOut;
};

constexpr std::array<Shot, 9> shots{{
    {"SCENE_PEDALS", L"pedals-off", scene::width, scene::height, false, false},
    {"SCENE_PEDALS", L"pedals-on", scene::width, scene::height, true, false},
    {"SCENE_AMP", L"amp-off", scene::width, scene::height, false, false},
    {"SCENE_AMP", L"amp-on", scene::width, scene::height, true, false},
    {"SCENE_CAB", L"cab", scene::width, scene::height, false, false},
    {"SCENE_RACK", L"rack-off", scene::width, scene::height, false, false},
    {"SCENE_RACK", L"rack-on", scene::width, scene::height, true, false},
    {"SCENE_MICROPHONE", L"microphone", 240, 300, false, true},
    {"SCENE_FADER", L"fader", 48, 32, false, true},
}};

int run(const std::wstring& wanted, const std::wstring& folder, int samples, float scale) {
    Renderer renderer;
    bool hasRendered = false;
    for (const Shot& shot : shots) {
        if (wanted != L"all" && std::wstring(shot.file).rfind(wanted, 0) != 0)
            continue;
        hasRendered = true;
        const float sharpness = shot.isCutOut && shot.width < 100 ? 2 * scale : scale;
        const int width = static_cast<int>(static_cast<float>(shot.width) * sharpness);
        const int height = static_cast<int>(static_cast<float>(shot.height) * sharpness);

        constexpr float inkScale = 5.0f;
        const std::string scene = shot.scene;
        const auto printed = [&](const std::vector<Label>& labels, const Drawing& marks) {
            return print(static_cast<int>(scene::width * inkScale),
                         static_cast<int>(scene::height * inkScale), inkScale, labels, marks);
        };
        const Mask ink = scene == "SCENE_AMP"      ? printed(ampLabels(), drawAmpMarks)
                         : scene == "SCENE_RACK"   ? printed(rackLabels(), drawRackMarks)
                         : scene == "SCENE_PEDALS" ? printed(pedalLabels(), drawPedalMarks)
                                                   : print(16, 16, 1.0f, {});
        constexpr float logoScale = 4.0f;
        const Mask letters =
            print(static_cast<int>(420 * logoScale), static_cast<int>(130 * logoScale), logoScale,
                  {{210, 66, 58.0f, L"Silverland", FW_BOLD, false, L"Segoe Script"}});
        const auto distances = distanceField(letters, logoScale, 24);

        const auto inkView =
            renderer.upload(ink.values.data(), ink.width, ink.height, DXGI_FORMAT_R8_UNORM, 1);
        const auto logoView = renderer.upload(distances.data(), letters.width, letters.height,
                                              DXGI_FORMAT_R32_FLOAT, 4);

        const auto start = GetTickCount64();
        auto picture = renderer.render(shot.scene, width, height, samples, shot.isLit,
                                       inkView.Get(), logoView.Get(), 1 / sharpness);
        if (!shot.isCutOut)
            addBloom(picture, 0.35f, static_cast<int>(7 * sharpness));
        save(picture, folder + L"/" + shot.file + (shot.isCutOut ? L".png" : L".jpg"),
             !shot.isCutOut);
        std::printf("%ls: %d x %d, %.1f s\n", shot.file, width, height,
                    static_cast<double>(GetTickCount64() - start) / 1000);
    }
    return hasRendered ? 0 : 1;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) {
        std::puts("silverland_studio <picture | all> <output folder> [samples] [scale]");
        return 1;
    }
    try {
        check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "COM");
        return run(argv[1], argv[2], argc > 3 ? std::stoi(argv[3]) : 1024,
                   argc > 4 ? std::stof(argv[4]) : 2.0f);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
