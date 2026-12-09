#include "pch.h"
#include "ImageOps.h"

namespace ImageOps
{
namespace
{
constexpr uint32_t kRgbMask = 0x00FFFFFF;

bool IsValidSize(int width, int height)
{
    return width > 0 && height > 0 && width <= kMaxImageSide && height <= kMaxImageSide;
}
}

uint32_t ToPixel(COLORREF color)
{
    return (static_cast<uint32_t>(GetRValue(color)) << 16) |
        (static_cast<uint32_t>(GetGValue(color)) << 8) |
        static_cast<uint32_t>(GetBValue(color));
}

COLORREF ToColor(uint32_t pixel)
{
    return RGB((pixel >> 16) & 0xFF, (pixel >> 8) & 0xFF, pixel & 0xFF);
}

uint32_t* Row(CImage& image, int y)
{
    // GetBits()는 항상 0번 행을 가리키고 GetPitch()는 방향에 따라 부호가 바뀐다.
    BYTE* bits = static_cast<BYTE*>(image.GetBits());
    return reinterpret_cast<uint32_t*>(bits + static_cast<ptrdiff_t>(image.GetPitch()) * y);
}

ImagePtr CreateCanvas(int width, int height, COLORREF fill)
{
    if (!IsValidSize(width, height))
        return nullptr;

    auto image = std::make_unique<CImage>();
    if (!image->Create(width, -height, 32))   // 음수 높이 = top-down DIB
        return nullptr;

    FillRect(*image, CRect(0, 0, width, height), fill);
    return image;
}

ImagePtr Clone(CImage& source)
{
    return CopyRect(source, CRect(0, 0, source.GetWidth(), source.GetHeight()), kWhite);
}

ImagePtr CopyRect(CImage& source, const CRect& rect, COLORREF outsideFill)
{
    ImagePtr result = CreateCanvas(rect.Width(), rect.Height(), outsideFill);
    if (result)
        Blit(*result, source, -rect.left, -rect.top);
    return result;
}

Snapshot Capture(CImage& image)
{
    GdiFlush();
    Snapshot snapshot;
    snapshot.width = image.GetWidth();
    snapshot.height = image.GetHeight();
    snapshot.pixels.resize(static_cast<size_t>(snapshot.width) * snapshot.height);

    for (int y = 0; y < snapshot.height; ++y)
    {
        std::memcpy(&snapshot.pixels[static_cast<size_t>(y) * snapshot.width],
            Row(image, y), sizeof(uint32_t) * snapshot.width);
    }
    return snapshot;
}

bool Restore(const Snapshot& snapshot, ImagePtr& image)
{
    if (!image || image->GetWidth() != snapshot.width || image->GetHeight() != snapshot.height)
    {
        ImagePtr created = CreateCanvas(snapshot.width, snapshot.height, kWhite);
        if (!created)
            return false;
        image = std::move(created);
    }

    GdiFlush();
    for (int y = 0; y < snapshot.height; ++y)
    {
        std::memcpy(Row(*image, y), &snapshot.pixels[static_cast<size_t>(y) * snapshot.width],
            sizeof(uint32_t) * snapshot.width);
    }
    return true;
}

bool Matches(const Snapshot& snapshot, CImage& image)
{
    if (image.GetWidth() != snapshot.width || image.GetHeight() != snapshot.height)
        return false;

    GdiFlush();
    for (int y = 0; y < snapshot.height; ++y)
    {
        if (std::memcmp(Row(image, y), &snapshot.pixels[static_cast<size_t>(y) * snapshot.width],
                sizeof(uint32_t) * snapshot.width) != 0)
            return false;
    }
    return true;
}

COLORREF GetPixelColor(CImage& image, int x, int y)
{
    if (x < 0 || y < 0 || x >= image.GetWidth() || y >= image.GetHeight())
        return CLR_INVALID;

    GdiFlush();
    return ToColor(Row(image, y)[x]);
}

void FillRect(CImage& image, const CRect& rect, COLORREF color)
{
    CRect area;
    if (!area.IntersectRect(rect, CRect(0, 0, image.GetWidth(), image.GetHeight())))
        return;

    GdiFlush();
    const uint32_t pixel = ToPixel(color);
    for (int y = area.top; y < area.bottom; ++y)
        std::fill_n(Row(image, y) + area.left, area.Width(), pixel);
}

void Blit(CImage& dest, CImage& source, int x, int y)
{
    const int x0 = (std::max)(0, x);
    const int y0 = (std::max)(0, y);
    const int x1 = (std::min)(dest.GetWidth(), x + source.GetWidth());
    const int y1 = (std::min)(dest.GetHeight(), y + source.GetHeight());
    if (x0 >= x1 || y0 >= y1)
        return;

    GdiFlush();
    for (int row = y0; row < y1; ++row)
    {
        std::memcpy(Row(dest, row) + x0, Row(source, row - y) + (x0 - x),
            sizeof(uint32_t) * (x1 - x0));
    }
}

bool FloodFill(CImage& image, int x, int y, COLORREF color)
{
    const int width = image.GetWidth();
    const int height = image.GetHeight();
    if (x < 0 || y < 0 || x >= width || y >= height)
        return false;

    GdiFlush();
    const uint32_t target = Row(image, y)[x] & kRgbMask;
    const uint32_t fill = ToPixel(color);
    if (target == fill)
        return false;

    // 스캔라인 채우기: 가로 구간 단위로 칠하고 위아래 줄의 새 구간 시작점만 스택에 넣는다.
    std::vector<POINT> stack;
    stack.push_back({ x, y });

    while (!stack.empty())
    {
        const POINT p = stack.back();
        stack.pop_back();

        uint32_t* row = Row(image, p.y);
        if ((row[p.x] & kRgbMask) != target)
            continue;

        int left = p.x;
        int right = p.x;
        while (left > 0 && (row[left - 1] & kRgbMask) == target)
            --left;
        while (right < width - 1 && (row[right + 1] & kRgbMask) == target)
            ++right;

        std::fill(row + left, row + right + 1, fill);

        for (int ny : { p.y - 1, p.y + 1 })
        {
            if (ny < 0 || ny >= height)
                continue;

            const uint32_t* next = Row(image, ny);
            bool inSpan = false;
            for (int i = left; i <= right; ++i)
            {
                const bool match = (next[i] & kRgbMask) == target;
                if (match && !inSpan)
                    stack.push_back({ i, ny });
                inSpan = match;
            }
        }
    }
    return true;
}

bool FloodFillFrom(CImage& image, CImage& reference, int x, int y, COLORREF color)
{
    const int width = image.GetWidth();
    const int height = image.GetHeight();
    if (reference.GetWidth() != width || reference.GetHeight() != height)
        return false;

    // 사본에 칠해 보고, 사본에서 바뀐 픽셀만 image에 옮긴다.
    ImagePtr filled = Clone(reference);
    if (!filled || !FloodFill(*filled, x, y, color))
        return false;

    const uint32_t fill = ToPixel(color);
    bool changed = false;
    for (int row = 0; row < height; ++row)
    {
        const uint32_t* before = Row(reference, row);
        const uint32_t* after = Row(*filled, row);
        uint32_t* dest = Row(image, row);
        for (int col = 0; col < width; ++col)
        {
            if (after[col] != before[col] && (dest[col] & kRgbMask) != fill)
            {
                dest[col] = fill;
                changed = true;
            }
        }
    }
    return changed;
}

void FlipHorizontal(CImage& image)
{
    GdiFlush();
    const int width = image.GetWidth();
    for (int y = 0; y < image.GetHeight(); ++y)
    {
        uint32_t* row = Row(image, y);
        std::reverse(row, row + width);
    }
}

void FlipVertical(CImage& image)
{
    GdiFlush();
    const int width = image.GetWidth();
    const int height = image.GetHeight();
    for (int y = 0; y < height / 2; ++y)
    {
        uint32_t* top = Row(image, y);
        std::swap_ranges(top, top + width, Row(image, height - 1 - y));
    }
}

void Invert(CImage& image)
{
    GdiFlush();
    const int width = image.GetWidth();
    for (int y = 0; y < image.GetHeight(); ++y)
    {
        uint32_t* row = Row(image, y);
        for (int x = 0; x < width; ++x)
            row[x] = (row[x] ^ kRgbMask) & kRgbMask;
    }
}

ImagePtr Rotate90(CImage& source, bool clockwise)
{
    const int width = source.GetWidth();
    const int height = source.GetHeight();
    ImagePtr result = CreateCanvas(height, width, kWhite);
    if (!result)
        return nullptr;

    GdiFlush();
    for (int y = 0; y < height; ++y)
    {
        const uint32_t* src = Row(source, y);
        for (int x = 0; x < width; ++x)
        {
            if (clockwise)
                Row(*result, x)[height - 1 - y] = src[x];
            else
                Row(*result, width - 1 - x)[y] = src[x];
        }
    }
    return result;
}

ImagePtr Resample(CImage& source, int width, int height)
{
    ImagePtr result = CreateCanvas(width, height, kWhite);
    if (!result)
        return nullptr;

    CImageDC dc(*result);
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    source.StretchBlt(dc, 0, 0, width, height, 0, 0, source.GetWidth(), source.GetHeight(), SRCCOPY);
    return result;
}

ImagePtr ResizeCanvas(CImage& source, int width, int height, COLORREF fill)
{
    ImagePtr result = CreateCanvas(width, height, fill);
    if (result)
        Blit(*result, source, 0, 0);
    return result;
}

ImagePtr LoadFromFile(const CString& path, CString& error)
{
    CImage source;
    if (FAILED(source.Load(path)))
    {
        error = _T("이미지 파일을 열 수 없습니다. 지원하는 형식인지 확인해 주세요.");
        return nullptr;
    }

    const int width = source.GetWidth();
    const int height = source.GetHeight();
    if (!IsValidSize(width, height))
    {
        error.Format(_T("이미지가 너무 큽니다. 가로, 세로 모두 %d픽셀 이하여야 합니다."), kMaxImageSide);
        return nullptr;
    }

    ImagePtr canvas = CreateCanvas(width, height, kWhite);
    if (!canvas)
    {
        error = _T("이미지를 담을 메모리가 부족합니다.");
        return nullptr;
    }

    if (source.GetBPP() == 32)
    {
        // CImage는 알파가 있는 PNG를 프리멀티플라이하지 않은 ARGB로 읽는다.
        // 흰 배경 위에 직접 합성한다. 알파가 모두 0이면 불투명 이미지로 본다.
        GdiFlush();
        bool hasAlpha = false;
        for (int y = 0; y < height && !hasAlpha; ++y)
        {
            const uint32_t* row = Row(source, y);
            for (int x = 0; x < width; ++x)
            {
                if (row[x] >> 24)
                {
                    hasAlpha = true;
                    break;
                }
            }
        }

        for (int y = 0; y < height; ++y)
        {
            const uint32_t* src = Row(source, y);
            uint32_t* dst = Row(*canvas, y);
            for (int x = 0; x < width; ++x)
            {
                const uint32_t p = src[x];
                if (!hasAlpha)
                {
                    dst[x] = p & kRgbMask;
                    continue;
                }
                const uint32_t a = p >> 24;
                auto blend = [a](uint32_t c) { return (c * a + 255 * (255 - a) + 127) / 255; };
                dst[x] = (blend((p >> 16) & 0xFF) << 16) | (blend((p >> 8) & 0xFF) << 8) | blend(p & 0xFF);
            }
        }
    }
    else
    {
        CImageDC dc(*canvas);
        source.BitBlt(dc, 0, 0, SRCCOPY);
    }
    return canvas;
}

bool SaveToFile(CImage& image, const CString& path)
{
    // JPEG, BMP 등 모든 형식에서 문제가 없도록 24bpp 사본으로 저장한다.
    CImage output;
    if (!output.Create(image.GetWidth(), image.GetHeight(), 24))
        return false;
    {
        CImageDC dc(output);
        image.BitBlt(dc, 0, 0, SRCCOPY);
    }
    return SUCCEEDED(output.Save(path));   // 형식은 확장자로 결정된다.
}

bool ClipboardHasImage()
{
    return IsClipboardFormatAvailable(CF_DIB) || IsClipboardFormatAvailable(CF_BITMAP);
}

bool CopyToClipboard(HWND owner, CImage& image)
{
    const int width = image.GetWidth();
    const int height = image.GetHeight();
    const size_t stride = (static_cast<size_t>(width) * 3 + 3) & ~static_cast<size_t>(3);
    const size_t size = sizeof(BITMAPINFOHEADER) + stride * height;

    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!memory)
        return false;

    auto* header = static_cast<BITMAPINFOHEADER*>(GlobalLock(memory));
    if (!header)
    {
        GlobalFree(memory);
        return false;
    }

    *header = BITMAPINFOHEADER{};
    header->biSize = sizeof(BITMAPINFOHEADER);
    header->biWidth = width;
    header->biHeight = height;   // 양수 = bottom-up
    header->biPlanes = 1;
    header->biBitCount = 24;
    header->biCompression = BI_RGB;
    header->biSizeImage = static_cast<DWORD>(stride * height);

    GdiFlush();
    BYTE* bits = reinterpret_cast<BYTE*>(header + 1);
    for (int y = 0; y < height; ++y)
    {
        const uint32_t* src = Row(image, y);
        BYTE* dst = bits + stride * (height - 1 - y);
        for (int x = 0; x < width; ++x)
        {
            dst[x * 3 + 0] = static_cast<BYTE>(src[x] & 0xFF);
            dst[x * 3 + 1] = static_cast<BYTE>((src[x] >> 8) & 0xFF);
            dst[x * 3 + 2] = static_cast<BYTE>((src[x] >> 16) & 0xFF);
        }
    }
    GlobalUnlock(memory);

    if (!OpenClipboard(owner))
    {
        GlobalFree(memory);
        return false;
    }
    EmptyClipboard();
    const bool ok = SetClipboardData(CF_DIB, memory) != nullptr;
    CloseClipboard();
    if (!ok)
        GlobalFree(memory);   // 성공하면 클립보드가 메모리를 소유한다.
    return ok;
}

ImagePtr PasteFromClipboard(HWND owner)
{
    if (!OpenClipboard(owner))
        return nullptr;

    ImagePtr result;
    HANDLE handle = GetClipboardData(CF_DIB);   // CF_BITMAP만 있어도 시스템이 CF_DIB를 합성한다.
    if (handle)
    {
        const auto* info = static_cast<const BITMAPINFO*>(GlobalLock(handle));
        if (info)
        {
            const BITMAPINFOHEADER& header = info->bmiHeader;
            const int width = header.biWidth;
            const int height = header.biHeight < 0 ? -header.biHeight : header.biHeight;

            DWORD colors = header.biClrUsed;
            if (colors == 0 && header.biBitCount <= 8)
                colors = 1u << header.biBitCount;
            size_t offset = header.biSize + colors * sizeof(RGBQUAD);
            if (header.biCompression == BI_BITFIELDS && header.biSize == sizeof(BITMAPINFOHEADER))
                offset += 3 * sizeof(DWORD);

            if (header.biSize >= sizeof(BITMAPINFOHEADER) && offset < GlobalSize(handle))
            {
                result = CreateCanvas(width, height, kWhite);
                if (result)
                {
                    const BYTE* bits = reinterpret_cast<const BYTE*>(info) + offset;
                    CImageDC dc(*result);
                    SetDIBitsToDevice(dc, 0, 0, width, height, 0, 0, 0, height, bits, info, DIB_RGB_COLORS);
                }
            }
            GlobalUnlock(handle);
        }
    }
    CloseClipboard();
    return result;
}
}
