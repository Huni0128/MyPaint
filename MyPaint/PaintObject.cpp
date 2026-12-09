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

ObjectPart PartAt(const PaintObject& object, CPoint point, int tolerance, bool emptyInterior)
{
    return std::visit(Overloaded{
        [&](const ShapeObject& shape)
        {
            const ShapeStyle& s = shape.style;
            CRgn outline;
            if (s.outline && BuildShapeRegion(shape, s.width + 2 * tolerance, false, outline) &&
                outline.PtInRegion(point))
            {
                return ObjectPart::Outline;
            }
            // 윤곽선이 없으면 테두리까지 안쪽이다. 선에는 안쪽이 없다.
            CRgn interior;
            if (shape.kind != ShapeKind::Line && (s.fill || emptyInterior) &&
                BuildShapeRegion(shape, 0, true, interior) && interior.PtInRegion(point))
            {
                return ObjectPart::Interior;
            }
            return ObjectPart::None;
        },
        [&](const TextObject&)
        {
            return HitTest(object, point, tolerance) ? ObjectPart::Text : ObjectPart::None;
        },
    }, object.data);
}

bool SetPartColor(PaintObject& object, ObjectPart part, COLORREF color)
{
    return std::visit(Overloaded{
        [&](ShapeObject& shape)
        {
            ShapeStyle& s = shape.style;
            if (part == ObjectPart::Outline && s.outlineColor != color)
            {
                s.outlineColor = color;
                return true;
            }
            if (part == ObjectPart::Interior && (s.fillColor != color || !s.fill))
            {
                s.fillColor = color;
                s.fill = true;   // 비어 있던 도형의 안쪽을 누르면 채운다.
                return true;
            }
            return false;
        },
        [&](TextObject& text)
        {
            if (part != ObjectPart::Text || text.color == color)
                return false;
            text.color = color;
            return true;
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

void SetOutlineFill(ShapeStyle& style, ShapeKind kind, bool outline, bool fill)
{
    style.fill = fill && kind != ShapeKind::Line;
    style.outline = outline || !style.fill;
}

bool ApplyStyle(PaintObject& object, StyleProperty property, const PaintState& state)
{
    // 값을 바꾸고 달라졌는지 알려 준다.
    auto assign = [](auto& field, const auto& value)
    {
        if (field == value)
            return false;
        field = value;
        return true;
    };

    return std::visit(Overloaded{
        [&](ShapeObject& shape)
        {
            ShapeStyle& style = shape.style;
            switch (property)
            {
            case StyleProperty::Color1:
                return assign(style.outlineColor, state.color1);
            case StyleProperty::Color2:
                return assign(style.fillColor, state.color2);
            case StyleProperty::Width:
                return assign(style.width, state.StrokeWidth());
            case StyleProperty::OutlineFill:
            {
                ShapeStyle next = style;
                SetOutlineFill(next, shape.kind, state.outline, state.fill);
                const bool changed = assign(style.outline, next.outline);
                return assign(style.fill, next.fill) || changed;
            }
            case StyleProperty::Font:
                return false;
            }
            return false;
        },
        [&](TextObject& text)
        {
            // 텍스트에는 글자색(색 1)과 글꼴만 있다.
            if (property == StyleProperty::Color1)
                return assign(text.color, state.color1);
            if (property == StyleProperty::Font && std::memcmp(&text.font, &state.font, sizeof(LOGFONTW)) != 0)
            {
                text.font = state.font;
                return true;
            }
            return false;
        },
    }, object.data);
}

std::vector<ResizeHandle> ResizeHandles(const PaintObject& object)
{
    return std::visit(Overloaded{
        [](const ShapeObject& shape) -> std::vector<ResizeHandle>
        {
            if (shape.kind == ShapeKind::Line)
                return { ResizeHandle::Start, ResizeHandle::End };
            return { ResizeHandle::TopLeft, ResizeHandle::Top, ResizeHandle::TopRight, ResizeHandle::Right,
                     ResizeHandle::BottomRight, ResizeHandle::Bottom, ResizeHandle::BottomLeft, ResizeHandle::Left };
        },
        [](const TextObject&) { return std::vector<ResizeHandle>{}; },
    }, object.data);
}

CRect ShapeBox(const ShapeObject& shape)
{
    return CRect((std::min)(shape.p0.x, shape.p1.x), (std::min)(shape.p0.y, shape.p1.y),
        (std::max)(shape.p0.x, shape.p1.x), (std::max)(shape.p0.y, shape.p1.y));
}

namespace
{
int Round(double value)
{
    return static_cast<int>(std::lround(value));
}

// 선 끝점 끌기. fixed는 움직이지 않는 끝점
bool ResizeLineEnd(CPoint& moving, CPoint fixed, CPoint originalMoving, CPoint target, bool keepAngle)
{
    CPoint result = target;
    if (keepAngle)
    {
        // 처음 방향의 직선 위로 투영한다(반대쪽으로 넘어가도 같은 직선 위).
        const double dx = originalMoving.x - fixed.x;
        const double dy = originalMoving.y - fixed.y;
        const double lengthSq = dx * dx + dy * dy;
        if (lengthSq > 0)
        {
            const double t = ((target.x - fixed.x) * dx + (target.y - fixed.y) * dy) / lengthSq;
            result = CPoint(fixed.x + Round(t * dx), fixed.y + Round(t * dy));
        }
    }
    if (result == fixed || result == moving)   // 길이 0 금지, 변화 없음
        return false;
    moving = result;
    return true;
}

bool ResizeBox(ShapeObject& shape, const ShapeObject& original, ResizeHandle handle, CPoint target, bool keepRatio)
{
    const CRect box0 = ShapeBox(original);
    const bool left = handle == ResizeHandle::TopLeft || handle == ResizeHandle::Left || handle == ResizeHandle::BottomLeft;
    const bool right = handle == ResizeHandle::TopRight || handle == ResizeHandle::Right || handle == ResizeHandle::BottomRight;
    const bool top = handle == ResizeHandle::TopLeft || handle == ResizeHandle::Top || handle == ResizeHandle::TopRight;
    const bool bottom = handle == ResizeHandle::BottomLeft || handle == ResizeHandle::Bottom || handle == ResizeHandle::BottomRight;

    // 움직이는 변은 반대쪽 변보다 최소 1 떨어져 있어야 한다(뒤집기와 크기 0 금지).
    CRect box = box0;
    if (left)   box.left = (std::min)(target.x, box0.right - 1);
    if (right)  box.right = (std::max)(target.x, box0.left + 1);
    if (top)    box.top = (std::min)(target.y, box0.bottom - 1);
    if (bottom) box.bottom = (std::max)(target.y, box0.top + 1);

    const int w0 = box0.Width();
    const int h0 = box0.Height();
    if (keepRatio && w0 > 0 && h0 > 0)
    {
        const bool horizontal = left || right;
        const bool vertical = top || bottom;
        int w = box.Width();
        int h = box.Height();
        if (horizontal && vertical)
        {
            // 모서리: 더 많이 늘린 쪽에 맞춘다.
            const double scale = (std::max)(static_cast<double>(w) / w0, static_cast<double>(h) / h0);
            w = (std::max)(1, Round(w0 * scale));
            h = (std::max)(1, Round(h0 * scale));
        }
        else if (horizontal)
        {
            h = (std::max)(1, Round(h0 * static_cast<double>(w) / w0));
        }
        else
        {
            w = (std::max)(1, Round(w0 * static_cast<double>(h) / h0));
        }

        // 움직이는 변의 반대쪽을 고정한다. 변 핸들이면 다른 축은 가운데를 유지한다.
        if (left)       box.left = box0.right - w;
        else if (right) box.right = box0.left + w;
        else
        {
            box.left = Round((box0.left + box0.right - w) / 2.0);
            box.right = box.left + w;
        }
        if (top)         box.top = box0.bottom - h;
        else if (bottom) box.bottom = box0.top + h;
        else
        {
            box.top = Round((box0.top + box0.bottom - h) / 2.0);
            box.bottom = box.top + h;
        }
    }

    const CPoint p0 = box.TopLeft();
    const CPoint p1 = box.BottomRight();
    if (ShapeBox(shape) == box)
        return false;
    shape.p0 = p0;
    shape.p1 = p1;
    return true;
}
}

bool Resize(PaintObject& object, const PaintObject& original, ResizeHandle handle, CPoint target, bool keepRatio)
{
    ShapeObject* shape = std::get_if<ShapeObject>(&object.data);
    const ShapeObject* shape0 = std::get_if<ShapeObject>(&original.data);
    if (!shape || !shape0 || handle == ResizeHandle::None)
        return false;

    if (shape->kind == ShapeKind::Line)
    {
        if (handle == ResizeHandle::Start)
            return ResizeLineEnd(shape->p0, shape0->p1, shape0->p0, target, keepRatio);
        if (handle == ResizeHandle::End)
            return ResizeLineEnd(shape->p1, shape0->p0, shape0->p1, target, keepRatio);
        return false;
    }
    if (handle == ResizeHandle::Start || handle == ResizeHandle::End)
        return false;
    return ResizeBox(*shape, *shape0, handle, target, keepRatio);
}
}
