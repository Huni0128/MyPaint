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

// x' = a·x + c·y + e, y' = b·x + d·y + f (XFORM과 같은 순서)
struct Affine
{
    double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
};

// first를 적용한 뒤 second를 적용하는 변환
Affine Then(const Affine& first, const Affine& second)
{
    return Affine{
        second.a * first.a + second.c * first.b,
        second.b * first.a + second.d * first.b,
        second.a * first.c + second.c * first.d,
        second.b * first.c + second.d * first.d,
        second.a * first.e + second.c * first.f + second.e,
        second.b * first.e + second.d * first.f + second.f,
    };
}

// 원래 모양의 영역 [0, w) × [0, h)를 o만큼 뒤집고 돌린 뒤, 그 왼쪽 위가 topLeft에 오게 옮기는 변환.
// 픽셀 경계 기준이라 돌린 결과가 돌린 영역 [0, h) × [0, w)에 꼭 맞는다.
Affine OrientationTransform(const Orientation& o, CSize size, CPoint topLeft)
{
    double w = size.cx;
    double h = size.cy;
    Affine m;
    if (o.mirror)
        m = Then(m, Affine{ -1, 0, 0, 1, w, 0 });         // x → w - x
    for (int i = 0; i < o.turns; ++i)
    {
        m = Then(m, Affine{ 0, 1, -1, 0, h, 0 });          // 시계 방향 90도: (x, y) → (h - y, x)
        std::swap(w, h);
    }
    return Then(m, Affine{ 1, 0, 0, 1, static_cast<double>(topLeft.x), static_cast<double>(topLeft.y) });
}

// 텍스트용: 방향이 있으면 dc에 world transform을 걸어, 원래 모양 좌표로 그린 것이 돌린 자리에 나오게 한다.
// (도형은 Shapes가 점을 직접 옮긴다. GDI 글자는 돌려 그릴 다른 방법이 없다)
// 기본 방향이면 아무것도 하지 않는다. 기존 변환(예: 미리 보기의 뷰포트) 위에 겹쳐 적용한다.
class OrientedScope
{
public:
    OrientedScope(CDC& dc, const Orientation& o, CSize localSize, CPoint topLeft)
        : m_dc(dc), m_active(!o.IsIdentity())
    {
        if (!m_active)
            return;
        m_oldMode = ::SetGraphicsMode(dc, GM_ADVANCED);
        ::GetWorldTransform(dc, &m_old);
        const Affine m = OrientationTransform(o, localSize, topLeft);
        const XFORM xform{ static_cast<FLOAT>(m.a), static_cast<FLOAT>(m.b), static_cast<FLOAT>(m.c),
                           static_cast<FLOAT>(m.d), static_cast<FLOAT>(m.e), static_cast<FLOAT>(m.f) };
        ::ModifyWorldTransform(dc, &xform, MWT_LEFTMULTIPLY);
    }
    ~OrientedScope()
    {
        if (!m_active)
            return;
        ::SetWorldTransform(m_dc, &m_old);   // GM_COMPATIBLE로 돌아가려면 먼저 원래 변환으로 되돌려야 한다.
        ::SetGraphicsMode(m_dc, m_oldMode);
    }
    OrientedScope(const OrientedScope&) = delete;
    OrientedScope& operator=(const OrientedScope&) = delete;

private:
    CDC& m_dc;
    bool m_active;
    int m_oldMode = GM_COMPATIBLE;
    XFORM m_old{};
};

// 텍스트를 돌리기 전 글자 영역의 크기
CSize TextLocalSize(const TextObject& text)
{
    return TextRender::Measure(text.font, text.text);
}

// ---- 90도 단위 회전/대칭 ----

// frame(W × H) 안의 픽셀 좌표를 op대로 옮긴다. ImageOps::Rotate90 / Flip과 같은 대응
CPoint MapPoint(CPoint p, FlipRotate op, CSize frame)
{
    switch (op)
    {
    case FlipRotate::RotateRight:    return CPoint(frame.cy - 1 - p.y, p.x);
    case FlipRotate::RotateLeft:     return CPoint(p.y, frame.cx - 1 - p.x);
    case FlipRotate::Rotate180:      return CPoint(frame.cx - 1 - p.x, frame.cy - 1 - p.y);
    case FlipRotate::FlipHorizontal: return CPoint(frame.cx - 1 - p.x, p.y);
    case FlipRotate::FlipVertical:   return CPoint(p.x, frame.cy - 1 - p.y);
    }
    return p;
}

// 오른쪽/아래를 뺀 사각형을 옮긴다.
CRect MapRect(const CRect& rect, FlipRotate op, CSize frame)
{
    const CPoint a = MapPoint(rect.TopLeft(), op, frame);
    const CPoint b = MapPoint(CPoint(rect.right - 1, rect.bottom - 1), op, frame);
    return CRect((std::min)(a.x, b.x), (std::min)(a.y, b.y), (std::max)(a.x, b.x) + 1, (std::max)(a.y, b.y) + 1);
}

// 지금 방향(뒤집고 돌림) 위에 op를 더한다.
// 가로 대칭 F와 회전 R은 F·R^t = R^(-t)·F 관계라서 대칭하면 회전 방향이 반대가 된다.
void Apply(Orientation& o, FlipRotate op)
{
    switch (op)
    {
    case FlipRotate::RotateRight: o.turns = (o.turns + 1) % 4; break;
    case FlipRotate::RotateLeft:  o.turns = (o.turns + 3) % 4; break;
    case FlipRotate::Rotate180:   o.turns = (o.turns + 2) % 4; break;
    case FlipRotate::FlipHorizontal:
        o.turns = (4 - o.turns) % 4;
        o.mirror = !o.mirror;
        break;
    case FlipRotate::FlipVertical:   // 세로 대칭 = 180도 회전 · 가로 대칭
        o.turns = (6 - o.turns) % 4;
        o.mirror = !o.mirror;
        break;
    }
}

CSize FrameAfter(CSize frame, FlipRotate op)
{
    const bool quarter = op == FlipRotate::RotateRight || op == FlipRotate::RotateLeft;
    return quarter ? CSize(frame.cy, frame.cx) : frame;
}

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
        Shapes::AddPath(dc, shape.kind, shape.p0, shape.p1, shape.orientation);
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
    // 90도나 270도 돌렸으면 가로세로가 바뀐다.
    CSize size = TextLocalSize(text);
    if (text.orientation.turns % 2)
        std::swap(size.cx, size.cy);
    return CRect(text.origin, size);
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
        [&](const ShapeObject& shape) { Shapes::Render(dc, shape.kind, shape.p0, shape.p1, shape.style, shape.orientation); },
        [&](const TextObject& text)
        {
            OrientedScope scope(dc, text.orientation, TextLocalSize(text), text.origin);
            const CPoint at = text.orientation.IsIdentity() ? text.origin : CPoint(0, 0);
            TextRender::Draw(dc, text.font, text.color, text.text, at);
        },
    }, object.data);
}

void Offset(PaintObject& object, CSize delta)
{
    std::visit(Overloaded{
        [&](ShapeObject& shape) { shape.p0 += delta; shape.p1 += delta; },
        [&](TextObject& text) { text.origin += delta; },
    }, object.data);
}

void Transform(PaintObject& object, FlipRotate op, CSize frame)
{
    std::visit(Overloaded{
        [&](ShapeObject& shape)
        {
            shape.p0 = MapPoint(shape.p0, op, frame);
            shape.p1 = MapPoint(shape.p1, op, frame);
            // 선은 끝점만 옮기면 된다. 상자 도형은 상자만 옮기면 삼각형, 화살표처럼 방향이 있는
            // 모양이 그대로 남으므로 방향도 바꾼다.
            if (shape.kind != ShapeKind::Line)
                Apply(shape.orientation, op);
        },
        [&](TextObject& text)
        {
            const CRect area = MapRect(TextBounds(text), op, frame);
            Apply(text.orientation, op);
            text.origin = area.TopLeft();
        },
    }, object.data);
}

void TransformInPlace(PaintObject& object, FlipRotate op)
{
    // 자기 상자를 frame으로 보고 돌린 뒤, 돌린 상자의 가운데가 원래 가운데에 오게 옮긴다.
    // (정수 나눗셈은 0 쪽으로 버리므로 네 번 돌리면 제자리로 돌아온다)
    const CRect frame = std::visit(Overloaded{
        [](const ShapeObject& shape)
        {
            const CRect box = ShapeBox(shape);
            return CRect(box.left, box.top, box.right + 1, box.bottom + 1);
        },
        [](const TextObject& text) { return TextBounds(text); },
    }, object.data);

    Offset(object, CSize(-frame.left, -frame.top));
    Transform(object, op, frame.Size());
    const CSize after = FrameAfter(frame.Size(), op);
    Offset(object, CSize(frame.left + (frame.Width() - after.cx) / 2, frame.top + (frame.Height() - after.cy) / 2));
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
