// Draws the Finpulse icon in the Windows 11 (Fluent) manner with Direct2D on a WIC bitmap: a white card with a thin
// Tiffany blue pulse line after the Fluent UI "Pulse" glyph.
// Writes src/resources/finpulse.ico and a preview sheet. Usage: mkicon <ico path> [preview.png]
#include <windows.h>
#include <d2d1.h>
#include <wincodec.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#define CHECK(x) do { HRESULT hr_ = (x); if (FAILED(hr_)) { printf("fail %s 0x%08lx line %d\n", #x, (unsigned long)hr_, __LINE__); exit(1); } } while (0)

static ID2D1Factory* fac;
static IWICImagingFactory* wic;

static D2D1_COLOR_F C(unsigned rgb, float a = 1) { return D2D1::ColorF(rgb, a); }

static ID2D1LinearGradientBrush* lin(ID2D1RenderTarget* rt, float x0, float y0, float x1, float y1, std::vector<std::pair<float, D2D1_COLOR_F>> st) {
    std::vector<D2D1_GRADIENT_STOP> s;
    for (auto& p : st) s.push_back({p.first, p.second});
    ID2D1GradientStopCollection* col = nullptr;
    CHECK(rt->CreateGradientStopCollection(s.data(), (UINT32)s.size(), &col));
    ID2D1LinearGradientBrush* b = nullptr;
    CHECK(rt->CreateLinearGradientBrush({{x0, y0}, {x1, y1}}, col, &b));
    col->Release();
    return b;
}
static ID2D1SolidColorBrush* solid(ID2D1RenderTarget* rt, unsigned c, float a) {
    ID2D1SolidColorBrush* b = nullptr;
    CHECK(rt->CreateSolidColorBrush(C(c, a), &b));
    return b;
}

// Finpulse: a white Windows 11 card (like the Scrolls sheet and the Zenithar page) with a thin pulse line in Tiffany
// blue. The pulse follows the "Pulse" glyph of Microsoft's Fluent UI System Icons (MIT), traced as a centre line.
static void draw(ID2D1RenderTarget* rt, int size) {
    rt->Clear(C(0, 0));
    float s = (float)size, k = s / 256.0f;
    bool tiny = size <= 24, small = size <= 48;
    float m = tiny ? 1.0f : std::round(s * 0.09f);
    float x0 = m, y0 = m, x1 = s - m, y1 = s - m - (small ? 0 : std::round(s * 0.015f));
    float r = tiny ? std::max(2.5f, s * 0.2f) : s * 0.17f;
    if (!small) {   // a soft, short shadow
        auto* sh = solid(rt, 0x000000, 0.022f);
        for (int i = 1; i <= 6; ++i) {
            float g = i * 1.2f * k;
            rt->FillRoundedRectangle({{x0 - g * 0.5f, y0 + g, x1 + g * 0.5f, y1 + g * 1.5f}, r + g, r + g}, sh);
        }
        sh->Release();
    }
    D2D1_ROUNDED_RECT card{{x0, y0, x1, y1}, r, r};
    auto* page = lin(rt, 0, y0, 0, y1, {{0.0f, C(0xFFFFFF)}, {1.0f, C(0xF1F4F8)}});
    rt->FillRoundedRectangle(card, page);
    page->Release();
    float sw = small ? 1.0f : 1.6f * k * 1.6f;
    auto* rim = solid(rt, 0x9AA6B4, tiny ? 0.85f : small ? 0.6f : 0.45f);
    rt->DrawRoundedRectangle({{x0 + sw / 2, y0 + sw / 2, x1 - sw / 2, y1 - sw / 2}, r, r}, rim, sw);
    rim->Release();
    // centre line of the Fluent "Pulse" glyph (32 px design grid)
    D2D1_POINT_2F g[] = {{4, 17}, {8, 17}, {11.5f, 6}, {17, 26}, {21.5f, 11}, {24, 17}, {28, 17}};
    float cw = x1 - x0, ch = y1 - y0;
    float u = cw * (tiny ? 0.80f : 0.70f) / 24.0f;          // glyph units to pixels
    float cx = x0 + cw / 2, cy = y0 + ch / 2;
    ID2D1PathGeometry* path = nullptr;
    CHECK(fac->CreatePathGeometry(&path));
    ID2D1GeometrySink* sink = nullptr;
    CHECK(path->Open(&sink));
    for (size_t i = 0; i < sizeof g / sizeof g[0]; ++i) {
        D2D1_POINT_2F p{cx + (g[i].x - 16) * u, cy + (g[i].y - 16) * u};
        if (i == 0) sink->BeginFigure(p, D2D1_FIGURE_BEGIN_HOLLOW); else sink->AddLine(p);
    }
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    CHECK(sink->Close());
    sink->Release();
    ID2D1StrokeStyle* st = nullptr;
    CHECK(fac->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
        D2D1_LINE_JOIN_ROUND), nullptr, 0, &st));
    float lw = std::max(tiny ? 1.5f : 1.8f, 2.0f * u);
    auto* line = lin(rt, x0, 0, x1, 0, {{0.0f, C(0x2ECFC9)}, {1.0f, C(0x0AA39E)}});
    rt->DrawGeometry(path, line, lw, st);
    line->Release(); st->Release(); path->Release();
}

static IWICBitmap* renderBmp(int size) {
    IWICBitmap* bmp = nullptr;
    CHECK(wic->CreateBitmap(size, size, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp));
    ID2D1RenderTarget* rt = nullptr;
    CHECK(fac->CreateWicBitmapRenderTarget(bmp, D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96), &rt));
    rt->BeginDraw();
    draw(rt, size);
    CHECK(rt->EndDraw());
    rt->Release();
    return bmp;
}

static std::vector<uint8_t> png(IWICBitmap* bmp) {
    UINT w = 0, h = 0;
    bmp->GetSize(&w, &h);
    IStream* st = nullptr;
    CreateStreamOnHGlobal(nullptr, TRUE, &st);
    IWICBitmapEncoder* enc = nullptr;
    CHECK(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc));
    CHECK(enc->Initialize(st, WICBitmapEncoderNoCache));
    IWICBitmapFrameEncode* fr = nullptr;
    CHECK(enc->CreateNewFrame(&fr, nullptr));
    CHECK(fr->Initialize(nullptr));
    CHECK(fr->SetSize(w, h));
    WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
    CHECK(fr->SetPixelFormat(&pf));
    IWICFormatConverter* conv = nullptr;
    CHECK(wic->CreateFormatConverter(&conv));
    CHECK(conv->Initialize(bmp, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom));
    CHECK(fr->WriteSource(conv, nullptr));
    CHECK(fr->Commit());
    CHECK(enc->Commit());
    STATSTG ss{};
    st->Stat(&ss, STATFLAG_NONAME);
    std::vector<uint8_t> out((size_t)ss.cbSize.QuadPart);
    LARGE_INTEGER z{};
    st->Seek(z, STREAM_SEEK_SET, nullptr);
    ULONG got = 0;
    st->Read(out.data(), (ULONG)out.size(), &got);
    conv->Release(); fr->Release(); enc->Release(); st->Release();
    return out;
}

static void put(const std::string& path, const std::vector<uint8_t>& d) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) { printf("cannot write %s\n", path.c_str()); exit(1); }
    fwrite(d.data(), 1, d.size(), f);
    fclose(f);
}

static void blit(ID2D1RenderTarget* rt, int size, float x, float y, float z = 1) {
    IWICBitmap* bm = renderBmp(size);
    ID2D1Bitmap* b = nullptr;
    CHECK(rt->CreateBitmapFromWicBitmap(bm, &b));
    rt->DrawBitmap(b, {x, y, x + size * z, y + size * z}, 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    b->Release();
    bm->Release();
}

int main(int argc, char** argv) {
    if (argc < 2) { printf("usage: mkicon <ico path> [preview.png]\n"); return 2; }
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    CHECK(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &fac));
    CHECK(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
    if (argc > 2) {   // preview: all sizes on the light and dark Windows backgrounds
        const int PW = 1120, PH = 460;
        IWICBitmap* prev = nullptr;
        CHECK(wic->CreateBitmap(PW, PH, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &prev));
        ID2D1RenderTarget* rt = nullptr;
        CHECK(fac->CreateWicBitmapRenderTarget(prev, D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96), &rt));
        rt->BeginDraw();
        auto* light = solid(rt, 0xF3F3F3, 1);
        auto* dark = solid(rt, 0x202020, 1);
        rt->FillRectangle({0, 0, PW / 2.0f, (float)PH}, light);
        rt->FillRectangle({PW / 2.0f, 0, (float)PW, (float)PH}, dark);
        for (int half = 0; half < 2; ++half) {
            float ox = half * PW / 2.0f + 20;
            blit(rt, 256, ox, 20);
            float x = ox + 290, y = 30;
            int sz[] = {16, 20, 24, 32, 40, 48, 64, 96};
            for (int s : sz) {
                if (x + s > ox + PW / 2.0f - 30) { x = ox + 290; y += 110; }
                blit(rt, s, x, y);
                x += s + 16;
            }
            float zx = ox;   // the three smallest sizes, four times enlarged pixel by pixel
            for (int s : {16, 20, 24, 32}) { blit(rt, s, zx, 300, 4); zx += s * 4 + 8; }
        }
        light->Release(); dark->Release();
        CHECK(rt->EndDraw());
        rt->Release();
        put(argv[2], png(prev));
        prev->Release();
    }
    int sizes[] = {16, 20, 24, 32, 40, 48, 64, 96, 128, 256};
    std::vector<std::vector<uint8_t>> pngs;
    for (int s : sizes) {
        IWICBitmap* b = renderBmp(s);
        pngs.push_back(png(b));
        b->Release();
    }
    std::vector<uint8_t> ico;
    auto w16 = [&](unsigned v) { ico.push_back(v & 255); ico.push_back((v >> 8) & 255); };
    auto w32 = [&](unsigned v) { w16(v & 0xFFFF); w16(v >> 16); };
    w16(0); w16(1); w16((unsigned)pngs.size());
    unsigned off = 6 + 16 * (unsigned)pngs.size();
    for (size_t i = 0; i < pngs.size(); ++i) {
        ico.push_back(sizes[i] >= 256 ? 0 : (uint8_t)sizes[i]);
        ico.push_back(sizes[i] >= 256 ? 0 : (uint8_t)sizes[i]);
        ico.push_back(0); ico.push_back(0);
        w16(1); w16(32);
        w32((unsigned)pngs[i].size());
        w32(off);
        off += (unsigned)pngs[i].size();
    }
    for (auto& p : pngs) ico.insert(ico.end(), p.begin(), p.end());
    put(argv[1], ico);
    printf("ok %zu bytes\n", ico.size());
    return 0;
}
