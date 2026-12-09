#pragma once

// 32bpp 위에서 아래(top-down) DIB로 된 CImage를 다루는 픽셀 연산 모음.
// 픽셀 형식은 0x00RRGGBB (메모리 순서 B, G, R, X)이다.
namespace ImageOps
{
using ImagePtr = std::unique_ptr<CImage>;

constexpr int kMaxImageSide = 16384;
const COLORREF kWhite = RGB(255, 255, 255);

// 실행 취소용 픽셀 사본
struct Snapshot
{
    int width = 0;
    int height = 0;
    std::vector<uint32_t> pixels;

    size_t Bytes() const { return pixels.size() * sizeof(uint32_t); }
};

uint32_t ToPixel(COLORREF color);
COLORREF ToColor(uint32_t pixel);
uint32_t* Row(CImage& image, int y);

ImagePtr CreateCanvas(int width, int height, COLORREF fill);
ImagePtr Clone(CImage& source);
ImagePtr CopyRect(CImage& source, const CRect& rect, COLORREF outsideFill);

Snapshot Capture(CImage& image);
bool Restore(const Snapshot& snapshot, ImagePtr& image);
// 사본과 이미지의 크기, 픽셀이 모두 같은지
bool Matches(const Snapshot& snapshot, CImage& image);

COLORREF GetPixelColor(CImage& image, int x, int y);
void FillRect(CImage& image, const CRect& rect, COLORREF color);
void Blit(CImage& dest, CImage& source, int x, int y);
bool FloodFill(CImage& image, int x, int y, COLORREF color);
// reference(같은 크기)에서 (x, y)와 이어진 같은 색 영역을 찾아 image의 그 픽셀만 칠한다.
// 화면에 보이는 그림을 경계로 쓰면서 비트맵에만 칠할 때 쓴다. 바뀐 픽셀이 없으면 false
bool FloodFillFrom(CImage& image, CImage& reference, int x, int y, COLORREF color);

void FlipHorizontal(CImage& image);
void FlipVertical(CImage& image);
void Invert(CImage& image);
ImagePtr Rotate90(CImage& source, bool clockwise);
ImagePtr Resample(CImage& source, int width, int height);
ImagePtr ResizeCanvas(CImage& source, int width, int height, COLORREF fill);

ImagePtr LoadFromFile(const CString& path, CString& error);
bool SaveToFile(CImage& image, const CString& path);

bool ClipboardHasImage();
bool CopyToClipboard(HWND owner, CImage& image);
ImagePtr PasteFromClipboard(HWND owner);
}
