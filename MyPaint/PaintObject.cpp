#include "pch.h"
#include "PaintObject.h"
#include "TextRender.h"
#include "Strokes.h"
#include "ImageOps.h"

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

// ---- 자유 그리기 자국 ----

// 자국의 한 구간을 그린다. 그리는 중에 비트맵에 바로 그리던 것과 같은 함수를 쓴다.
void DrawStrokeSegment(CDC& dc, const StrokeObject& stroke, CPoint a, CPoint b)
{
    switch (stroke.kind)
    {
    case StrokeKind::Pencil:
        Strokes::DrawSquareLine(dc, a, b, stroke.width, stroke.color);
        break;
    case StrokeKind::Brush:
        Strokes::DrawRoundLine(dc, a, b, stroke.width, stroke.color);
        break;
    case StrokeKind::Calligraphy:
        Strokes::DrawCalligraphy(dc, a, b, Strokes::CalligraphyNib(stroke.width), stroke.color, stroke.nib);
        break;
    }
}

// 첫 점은 점 하나, 그다음부터는 앞 점과 이은 구간 (마우스를 누른 순간부터 그리던 순서 그대로)
template <class Fn>
void ForEachSegment(const StrokeObject& stroke, Fn&& fn)
{
    for (size_t i = 0; i < stroke.points.size(); ++i)
        fn(stroke.points[i ? i - 1 : 0], stroke.points[i]);
}

// 펜이 지나간 점에서 바깥으로 칠하는 거리 (픽셀)
int StrokeReach(const StrokeObject& stroke)
{
    if (stroke.kind == StrokeKind::Calligraphy)
        return Strokes::CalligraphyHalfNib(Strokes::CalligraphyNib(stroke.width));
    return stroke.width / 2;
}

// 지나간 점을 감싸는 사각형 (오른쪽/아래 포함)
CRect StrokePointBox(const StrokeObject& stroke)
{
    if (stroke.points.empty())
        return CRect();
    CRect box(stroke.points.front(), stroke.points.front());
    for (const CPoint& p : stroke.points)
    {
        box.left = (std::min)(box.left, p.x);
        box.top = (std::min)(box.top, p.y);
        box.right = (std::max)(box.right, p.x);
        box.bottom = (std::max)(box.bottom, p.y);
    }
    return box;
}

CRect StrokeBounds(const StrokeObject& stroke)
{
    if (stroke.points.empty())
        return CRect();
    // 펜 모양마다 끝 픽셀이 한두 칸 차이 나므로 넉넉하게 잡는다.
    CRect box = StrokePointBox(stroke);
    const int reach = StrokeReach(stroke) + 1;
    return CRect(box.left - reach, box.top - reach, box.right + reach + 2, box.bottom + reach + 2);
}

double DistanceSquared(CPoint p, CPoint a, CPoint b)
{
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double lengthSq = dx * dx + dy * dy;
    double t = lengthSq > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / lengthSq : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    const double ex = a.x + t * dx - p.x;
    const double ey = a.y + t * dy - p.y;
    return ex * ex + ey * ey;
}

bool StrokeHitTest(const StrokeObject& stroke, CPoint point, int tolerance)
{
    // 펜이 지나간 선에서 펜 반지름(캘리그래피는 펜촉의 반 대각선) + tolerance 안이면 맞은 것
    const double pen = stroke.kind == StrokeKind::Calligraphy
        ? StrokeReach(stroke) * 1.4142
        : (std::max)(1, stroke.width) / 2.0;
    const double radius = pen + tolerance + 0.5;
    bool hit = false;
    ForEachSegment(stroke, [&](CPoint a, CPoint b)
    {
        hit = hit || DistanceSquared(point, a, b) <= radius * radius;
    });
    return hit;
}

// ---- 그림 조각 ----

uint32_t Alpha(uint32_t pixel) { return pixel >> 24; }

CSize PieceSize(const ImageObject& piece)
{
    return CSize(piece.pixels->GetWidth(), piece.pixels->GetHeight());
}

CRect PieceRect(const ImageObject& piece)
{
    return CRect(piece.origin, PieceSize(piece));
}

// 모두 비어 있는(알파 0) 32bpp 알파 이미지
std::shared_ptr<CImage> CreatePiece(int width, int height)
{
    auto image = std::make_shared<CImage>();
    if (width <= 0 || height <= 0 || !image->Create(width, -height, 32, CImage::createAlphaChannel))
        return nullptr;
    for (int y = 0; y < height; ++y)
        std::fill_n(ImageOps::Row(*image, y), width, 0u);
    return image;
}

// 고치기 전에 부른다. 실행 취소 기록 등 다른 곳에서도 쓰고 있는 이미지면 복사해서 바꾼다.
CImage* WritablePixels(ImageObject& piece)
{
    if (piece.pixels.use_count() > 1)
    {
        const CSize size = PieceSize(piece);
        std::shared_ptr<CImage> copy = CreatePiece(size.cx, size.cy);
        if (!copy)
            return nullptr;
        for (int y = 0; y < size.cy; ++y)
            std::copy_n(ImageOps::Row(*piece.pixels, y), size.cx, ImageOps::Row(*copy, y));
        piece.pixels = std::move(copy);
    }
    return piece.pixels.get();
}

bool ImageHitTest(const ImageObject& piece, CPoint point, int tolerance)
{
    // 반투명 가장자리는 빼고, 어느 정도 보이는 픽셀이 tolerance 안에 있으면 맞은 것
    constexpr uint32_t kVisibleAlpha = 32;
    const CSize size = PieceSize(piece);
    const int lx = point.x - piece.origin.x;
    const int ly = point.y - piece.origin.y;
    const int w = size.cx;
    const int h = size.cy;
    for (int y = (std::max)(0, ly - tolerance); y <= (std::min)(h - 1, ly + tolerance); ++y)
    {
        const uint32_t* row = ImageOps::Row(*piece.pixels, y);
        for (int x = (std::max)(0, lx - tolerance); x <= (std::min)(w - 1, lx + tolerance); ++x)
        {
            if (Alpha(row[x]) >= kVisibleAlpha)
                return true;
        }
    }
    return false;
}

// 그림 조각을 op대로 돌리거나 뒤집은 새 이미지
std::shared_ptr<CImage> TransformPixels(const ImageObject& piece, FlipRotate op)
{
    const CSize size = PieceSize(piece);
    const CSize after = FrameAfter(size, op);
    std::shared_ptr<CImage> result = CreatePiece(after.cx, after.cy);
    if (!result)
        return nullptr;
    for (int y = 0; y < size.cy; ++y)
    {
        const uint32_t* src = ImageOps::Row(*piece.pixels, y);
        for (int x = 0; x < size.cx; ++x)
        {
            const CPoint q = MapPoint(CPoint(x, y), op, size);
            ImageOps::Row(*result, q.y)[q.x] = src[x];
        }
    }
    return result;
}
}

CRect Bounds(const PaintObject& object)
{
    return std::visit(Overloaded{
        [](const ShapeObject& shape) { return ShapeBounds(shape); },
        [](const TextObject& text) { return TextBounds(text); },
        [](const StrokeObject& stroke) { return StrokeBounds(stroke); },
        [](const ImageObject& piece) { return PieceRect(piece); },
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
        [&](const StrokeObject& stroke) { return StrokeHitTest(stroke, point, tolerance); },
        [&](const ImageObject& piece) { return ImageHitTest(piece, point, tolerance); },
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
        [&](const StrokeObject& stroke)
        {
            // 자국은 선처럼 한 가지 색이라 Outline으로 본다.
            return StrokeHitTest(stroke, point, tolerance) ? ObjectPart::Outline : ObjectPart::None;
        },
        [&](const ImageObject& piece)
        {
            // 칠할 픽셀을 바로 누른 경우만 (주변 픽셀을 칠하면 엉뚱한 영역이 바뀐다)
            return ImageHitTest(piece, point, 0) ? ObjectPart::Pixels : ObjectPart::None;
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
        [&](StrokeObject& stroke)
        {
            if (part != ObjectPart::Outline || stroke.color == color)
                return false;
            stroke.color = color;
            return true;
        },
        [](ImageObject&) { return false; },   // FillPixels로 칠한다.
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
        [&](const StrokeObject& stroke)
        {
            ForEachSegment(stroke, [&](CPoint a, CPoint b) { DrawStrokeSegment(dc, stroke, a, b); });
        },
        [&](const ImageObject& piece) { piece.pixels->AlphaBlend(dc.GetSafeHdc(), piece.origin.x, piece.origin.y); },
    }, object.data);
}

void Offset(PaintObject& object, CSize delta)
{
    std::visit(Overloaded{
        [&](ShapeObject& shape) { shape.p0 += delta; shape.p1 += delta; },
        [&](TextObject& text) { text.origin += delta; },
        [&](StrokeObject& stroke)
        {
            for (CPoint& p : stroke.points)
                p += delta;
        },
        [&](ImageObject& piece) { piece.origin += delta; },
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
        [&](StrokeObject& stroke)
        {
            for (CPoint& p : stroke.points)
                p = MapPoint(p, op, frame);
            // 펜촉 기울기는 방향만 바뀐다(크기 1×1 안에서 옮기면 원점이 그대로라 방향만 남는다).
            stroke.nib = MapPoint(stroke.nib, op, CSize(1, 1));
        },
        [&](ImageObject& piece)
        {
            std::shared_ptr<CImage> pixels = TransformPixels(piece, op);
            if (!pixels)
                return;   // 메모리 부족: 그대로 둔다.
            piece.origin = MapRect(PieceRect(piece), op, frame).TopLeft();
            piece.pixels = std::move(pixels);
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
        [](const StrokeObject& stroke)
        {
            const CRect box = StrokePointBox(stroke);
            return CRect(box.left, box.top, box.right + 1, box.bottom + 1);
        },
        [](const ImageObject& piece) { return PieceRect(piece); },
    }, object.data);

    Offset(object, CSize(-frame.left, -frame.top));
    Transform(object, op, frame.Size());
    const CSize after = FrameAfter(frame.Size(), op);
    Offset(object, CSize(frame.left + (frame.Width() - after.cx) / 2, frame.top + (frame.Height() - after.cy) / 2));
}

std::optional<ImageObject> ToImage(const PaintObject& object)
{
    if (const ImageObject* piece = std::get_if<ImageObject>(&object.data))
        return *piece;

    const CRect box = Bounds(object);
    if (box.IsRectEmpty())
        return std::nullopt;

    // 흰 바탕과 검은 바탕에 한 번씩 그려 보면 픽셀마다 덮은 정도(알파)와 색을 알 수 있다.
    //   흰 바탕 = 색·a + 255·(1 - a), 검은 바탕 = 색·a  →  a = 1 - (흰 - 검) / 255, 미리 곱한 색 = 검은 바탕 값
    // 안티앨리어싱된 글자 가장자리도 반투명 픽셀로 그대로 옮겨진다.
    auto renderOn = [&](COLORREF background) -> ImageOps::ImagePtr
    {
        ImageOps::ImagePtr layer = ImageOps::CreateCanvas(box.Width(), box.Height(), background);
        if (layer)
        {
            CImageDC hdc(*layer);
            CDC* dc = CDC::FromHandle(hdc);
            const int saved = dc->SaveDC();   // CImage는 DC를 캐시해 다른 이미지와 함께 쓰므로 바꾼 좌표 원점을 되돌려 둔다.
            dc->SetViewportOrg(-box.left, -box.top);
            Render(*dc, object);
            dc->RestoreDC(saved);
        }
        return layer;
    };
    ImageOps::ImagePtr onWhite = renderOn(RGB(255, 255, 255));
    ImageOps::ImagePtr onBlack = renderOn(RGB(0, 0, 0));
    std::shared_ptr<CImage> pixels = CreatePiece(box.Width(), box.Height());
    if (!onWhite || !onBlack || !pixels)
        return std::nullopt;

    GdiFlush();
    bool visible = false;
    for (int y = 0; y < box.Height(); ++y)
    {
        const uint32_t* white = ImageOps::Row(*onWhite, y);
        const uint32_t* black = ImageOps::Row(*onBlack, y);
        uint32_t* dest = ImageOps::Row(*pixels, y);
        for (int x = 0; x < box.Width(); ++x)
        {
            int alpha = 255;
            uint32_t color = 0;
            for (int shift = 0; shift < 24; shift += 8)
            {
                const int w = (white[x] >> shift) & 0xFF;
                const int b = (black[x] >> shift) & 0xFF;
                alpha = (std::min)(alpha, 255 - (std::max)(0, w - b));
            }
            if (alpha == 0)
                continue;
            for (int shift = 0; shift < 24; shift += 8)
                color |= static_cast<uint32_t>((std::min)(static_cast<int>((black[x] >> shift) & 0xFF), alpha)) << shift;
            dest[x] = (static_cast<uint32_t>(alpha) << 24) | color;
            visible = true;
        }
    }
    if (!visible)
        return std::nullopt;
    return ImageObject{ box.TopLeft(), std::move(pixels) };
}

bool EraseAlong(ImageObject& piece, CPoint a, CPoint b, int size)
{
    // 지우개가 덮는 모양을 흑백 마스크에 비트맵 지우개와 같은 함수로 그린다.
    CRect area((std::min)(a.x, b.x), (std::min)(a.y, b.y), (std::max)(a.x, b.x) + 1, (std::max)(a.y, b.y) + 1);
    area.InflateRect(size + 1, size + 1);
    if (!area.IntersectRect(area, PieceRect(piece)))
        return false;

    ImageOps::ImagePtr mask = ImageOps::CreateCanvas(area.Width(), area.Height(), RGB(0, 0, 0));
    if (!mask)
        return false;
    {
        CImageDC hdc(*mask);
        CDC* dc = CDC::FromHandle(hdc);
        const int saved = dc->SaveDC();   // CImage는 DC를 캐시해 다른 이미지와 함께 쓰므로 바꾼 좌표 원점을 되돌려 둔다.
        dc->SetViewportOrg(-area.left, -area.top);
        Strokes::DrawSquareLine(*dc, a, b, size, RGB(255, 255, 255));
        dc->RestoreDC(saved);
    }
    GdiFlush();

    // 먼저 지울 픽셀이 있는지 보고, 있을 때만 이미지를 고친다(공유 중이면 복사가 일어나므로).
    auto forEachCovered = [&](auto&& fn)
    {
        for (int y = 0; y < area.Height(); ++y)
        {
            const uint32_t* m = ImageOps::Row(*mask, y);
            const int py = area.top + y - piece.origin.y;
            for (int x = 0; x < area.Width(); ++x)
            {
                if (m[x] & 0xFFFFFF)
                    fn(area.left + x - piece.origin.x, py);
            }
        }
    };
    bool any = false;
    forEachCovered([&](int x, int y) { any = any || ImageOps::Row(*piece.pixels, y)[x] != 0; });
    if (!any)
        return false;

    CImage* pixels = WritablePixels(piece);
    if (!pixels)
        return false;
    forEachCovered([&](int x, int y) { ImageOps::Row(*pixels, y)[x] = 0; });
    return true;
}

std::vector<ImageObject> SplitPieces(const ImageObject& piece)
{
    const CSize size = PieceSize(piece);
    const int width = size.cx;
    std::vector<int> label(static_cast<size_t>(width) * size.cy, -1);
    auto pixelAt = [&](int x, int y) { return ImageOps::Row(*piece.pixels, y)[x]; };

    std::vector<ImageObject> pieces;
    std::vector<POINT> stack;
    std::vector<POINT> members;
    for (int sy = 0; sy < size.cy; ++sy)
    {
        for (int sx = 0; sx < width; ++sx)
        {
            if (pixelAt(sx, sy) == 0 || label[sy * width + sx] >= 0)
                continue;

            // 8방향으로 이어진 픽셀을 모은다.
            const int id = static_cast<int>(pieces.size());
            members.clear();
            stack.assign(1, POINT{ sx, sy });
            label[sy * width + sx] = id;
            CRect box(sx, sy, sx + 1, sy + 1);
            while (!stack.empty())
            {
                const POINT p = stack.back();
                stack.pop_back();
                members.push_back(p);
                box.left = (std::min)(box.left, static_cast<LONG>(p.x));
                box.top = (std::min)(box.top, static_cast<LONG>(p.y));
                box.right = (std::max)(box.right, static_cast<LONG>(p.x + 1));
                box.bottom = (std::max)(box.bottom, static_cast<LONG>(p.y + 1));
                for (int dy = -1; dy <= 1; ++dy)
                {
                    for (int dx = -1; dx <= 1; ++dx)
                    {
                        const int nx = p.x + dx;
                        const int ny = p.y + dy;
                        if (nx < 0 || ny < 0 || nx >= width || ny >= size.cy)
                            continue;
                        int& l = label[ny * width + nx];
                        if (l < 0 && pixelAt(nx, ny) != 0)
                        {
                            l = id;
                            stack.push_back({ nx, ny });
                        }
                    }
                }
            }

            std::shared_ptr<CImage> pixels = CreatePiece(box.Width(), box.Height());
            if (!pixels)
                continue;
            for (const POINT& p : members)
                ImageOps::Row(*pixels, p.y - box.top)[p.x - box.left] = pixelAt(p.x, p.y);
            pieces.push_back(ImageObject{ piece.origin + box.TopLeft(), std::move(pixels) });
        }
    }
    return pieces;
}

bool FillPixels(PaintObject& object, CPoint point, COLORREF color)
{
    ImageObject* piece = std::get_if<ImageObject>(&object.data);
    if (!piece)
        return false;
    const CSize size = PieceSize(*piece);
    const CPoint start = point - piece->origin;
    if (start.x < 0 || start.y < 0 || start.x >= size.cx || start.y >= size.cy)
        return false;

    // 알파까지 같은 픽셀만 칠한다. 빈 곳(알파 0)과 반투명 가장자리는 그대로 둔다.
    const uint32_t target = ImageOps::Row(*piece->pixels, start.y)[start.x];
    const uint32_t fill = 0xFF000000u | ImageOps::ToPixel(color);
    if (Alpha(target) == 0 || target == fill)
        return false;

    CImage* pixels = WritablePixels(*piece);
    if (!pixels)
        return false;
    std::vector<POINT> stack{ POINT{ start.x, start.y } };
    while (!stack.empty())
    {
        const POINT p = stack.back();
        stack.pop_back();
        uint32_t& pixel = ImageOps::Row(*pixels, p.y)[p.x];
        if (pixel != target)
            continue;
        pixel = fill;
        if (p.x > 0) stack.push_back({ p.x - 1, p.y });
        if (p.x < size.cx - 1) stack.push_back({ p.x + 1, p.y });
        if (p.y > 0) stack.push_back({ p.x, p.y - 1 });
        if (p.y < size.cy - 1) stack.push_back({ p.x, p.y + 1 });
    }
    return true;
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
        [&](StrokeObject& stroke)
        {
            // 자국에는 색 하나(색 1)와 두께만 있다.
            if (property == StyleProperty::Color1)
                return assign(stroke.color, state.color1);
            if (property == StyleProperty::Width)
                return assign(stroke.width, state.StrokeWidth());
            return false;
        },
        [](ImageObject&) { return false; },   // 그림 조각에는 바꿀 속성이 없다.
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
        [](const StrokeObject&) { return std::vector<ResizeHandle>{}; },
        [](const ImageObject&) { return std::vector<ResizeHandle>{}; },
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
