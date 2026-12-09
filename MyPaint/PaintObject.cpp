#include "pch.h"
#include "PaintObject.h"
#include "TextRender.h"

namespace PaintObjects
{
namespace
{
// std::visit에 종류별 람다를 묶어 넘기기 위한 도우미
template <class... Ts> struct Overloaded : Ts... { using Ts::operator()...; };
template <class... Ts> Overloaded(Ts...) -> Overloaded<Ts...>;

// 도형이 차지하는 영역을 GDI 경로로 만든다.
// strokeWidth > 0이면 그 굵기로 윤곽선을 넓힌 영역을, withInterior면 안쪽 영역을 합친다.
// 그리기와 같은 Shapes::AddPath, Shapes::CreateOutlinePen을 써서 모양과 이음새가 그대로 맞는다.
bool BuildShapeRegion(const ShapeObject& shape, int strokeWidth, bool withInterior, CRgn& region)
{
    CDC dc;
    if (!dc.CreateCompatibleDC(nullptr) || !region.CreateRectRgn(0, 0, 0, 0))
        return false;

    auto addPathRegion = [&](bool widen)
    {
        dc.BeginPath();
        Shapes::AddPath(dc, shape.kind, shape.p0, shape.p1);
        dc.EndPath();
        if (widen)
            dc.WidenPath();
        HRGN pathRegion = ::PathToRegion(dc);   // 경로를 소비한다
        if (pathRegion)
        {
            ::CombineRgn(region, region, pathRegion, RGN_OR);
            ::DeleteObject(pathRegion);
        }
    };

    if (withInterior && shape.kind != ShapeKind::Line)
        addPathRegion(false);

    if (strokeWidth > 0)
    {
        // WidenPath는 굵기 2 이상인 펜에서만 동작한다.
        ShapeStyle widened = shape.style;
        widened.outline = true;
        widened.width = (std::max)(2, strokeWidth);
        CPen pen;
        Shapes::CreateOutlinePen(pen, shape.kind, widened);
        CPen* oldPen = dc.SelectObject(&pen);
        addPathRegion(true);
        dc.SelectObject(oldPen);
    }
    return true;
}

CRect ShapeBounds(const ShapeObject& shape)
{
    const ShapeStyle& s = shape.style;
    const bool interior = s.fill || !s.outline;
    CRgn region;
    CRect box;
    if (BuildShapeRegion(shape, s.outline ? s.width : 0, interior, region) &&
        region.GetRgnBox(box) != NULLREGION)
    {
        return box;
    }

    // 크기가 0인 도형 등 영역이 비면 두 점을 감싸는 사각형
    return CRect((std::min)(shape.p0.x, shape.p1.x), (std::min)(shape.p0.y, shape.p1.y),
        (std::max)(shape.p0.x, shape.p1.x) + 1, (std::max)(shape.p0.y, shape.p1.y) + 1);
}

bool ShapeHitTest(const ShapeObject& shape, CPoint point, int tolerance)
{
    const ShapeStyle& s = shape.style;
    const int stroke = (s.outline ? s.width : 0) + 2 * tolerance;
    CRgn region;
    return BuildShapeRegion(shape, stroke, s.fill, region) && region.PtInRegion(point);
}

CRect TextBounds(const TextObject& text)
{
    return CRect(text.origin, TextRender::Measure(text.font, text.text));
}
}

CRect Bounds(const PaintObject& object)
{
    return std::visit(Overloaded{
        [](const ShapeObject& shape) { return ShapeBounds(shape); },
        [](const TextObject& text) { return TextBounds(text); },
    }, object.data);
}

bool HitTest(const PaintObject& object, CPoint point, int tolerance)
{
    return std::visit(Overloaded{
        [&](const ShapeObject& shape) { return ShapeHitTest(shape, point, tolerance); },
        [&](const TextObject& text)
        {
            CRect box = TextBounds(text);
            box.InflateRect(tolerance, tolerance);
            return box.PtInRect(point) != FALSE;
        },
    }, object.data);
}

void Render(CDC& dc, const PaintObject& object)
{
    std::visit(Overloaded{
        [&](const ShapeObject& shape) { Shapes::Render(dc, shape.kind, shape.p0, shape.p1, shape.style); },
        [&](const TextObject& text) { TextRender::Draw(dc, text.font, text.color, text.text, text.origin); },
    }, object.data);
}

void Offset(PaintObject& object, CSize delta)
{
    std::visit(Overloaded{
        [&](ShapeObject& shape) { shape.p0 += delta; shape.p1 += delta; },
        [&](TextObject& text) { text.origin += delta; },
    }, object.data);
}
}
