#include "pch.h"
#include "Strokes.h"

namespace Strokes
{
namespace
{
void DrawPixelLine(CDC& dc, CPoint a, CPoint b, COLORREF color)
{
    CPen pen(PS_SOLID, 1, color);
    CPen* old = dc.SelectObject(&pen);
    dc.MoveTo(a);
    dc.LineTo(b);
    dc.SelectObject(old);
    dc.SetPixelV(b, color);   // LineTo가 빼먹는 끝점
}
}

void DrawSquareLine(CDC& dc, CPoint a, CPoint b, int width, COLORREF color)
{
    if (width <= 1)
    {
        DrawPixelLine(dc, a, b, color);
        return;
    }

    LOGBRUSH lb{ BS_SOLID, color, 0 };
    CPen pen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_SQUARE | PS_JOIN_MITER, width, &lb);
    CPen* old = dc.SelectObject(&pen);
    dc.MoveTo(a);
    dc.LineTo(b);
    dc.SelectObject(old);

    // 길이가 0인 선은 GDI가 그리지 않으므로 끝점에 사각형을 찍는다.
    const int half = width / 2;
    dc.FillSolidRect(b.x - half, b.y - half, width, width, color);
}

void DrawRoundLine(CDC& dc, CPoint a, CPoint b, int width, COLORREF color)
{
    if (width <= 1)
    {
        DrawPixelLine(dc, a, b, color);
        return;
    }

    LOGBRUSH lb{ BS_SOLID, color, 0 };
    CPen pen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND, width, &lb);
    CPen* oldPen = dc.SelectObject(&pen);
    dc.MoveTo(a);
    dc.LineTo(b);

    CBrush brush(color);
    CBrush* oldBrush = dc.SelectObject(&brush);
    dc.SelectStockObject(NULL_PEN);
    const int half = width / 2;
    dc.Ellipse(b.x - half, b.y - half, b.x - half + width + 1, b.y - half + width + 1);
    dc.SelectObject(oldBrush);
    dc.SelectObject(oldPen);
}

int CalligraphyNib(int width)
{
    return (std::max)(4, width * 3);
}

int CalligraphyHalfNib(int nib)
{
    return (std::max)(1, static_cast<int>(std::lround(nib * 0.35)));
}

void DrawCalligraphy(CDC& dc, CPoint a, CPoint b, int nib, COLORREF color, CPoint direction)
{
    const int d = CalligraphyHalfNib(nib);
    const CPoint v(direction.x * d, direction.y * d);
    const CPoint points[] = { a + v, b + v, b - v, a - v };

    CPen pen(PS_SOLID, 1, color);
    CBrush brush(color);
    CPen* oldPen = dc.SelectObject(&pen);
    CBrush* oldBrush = dc.SelectObject(&brush);
    dc.Polygon(points, 4);
    dc.SelectObject(oldBrush);
    dc.SelectObject(oldPen);
}
}
