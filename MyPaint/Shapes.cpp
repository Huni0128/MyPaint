#include "pch.h"
#include "Shapes.h"

namespace Shapes
{
namespace
{
constexpr double kPi = 3.14159265358979323846;

struct Box
{
    double left, top, right, bottom;
    double Width() const { return right - left; }
    double Height() const { return bottom - top; }
    double CenterX() const { return (left + right) / 2; }
    double CenterY() const { return (top + bottom) / 2; }
    // 상자 안의 상대 좌표(0~1)를 점으로 변환
    CPoint At(double u, double v) const
    {
        return CPoint(static_cast<int>(std::lround(left + u * Width())),
            static_cast<int>(std::lround(top + v * Height())));
    }
};

// 정다각형(innerRatio > 0이면 별 모양)을 위쪽 꼭짓점부터 만들어 상자에 꽉 차게 맞춘다.
std::vector<CPoint> RegularPolygon(const Box& box, int corners, double innerRatio)
{
    const int count = innerRatio > 0 ? corners * 2 : corners;
    std::vector<double> xs(count), ys(count);
    for (int i = 0; i < count; ++i)
    {
        const double angle = -kPi / 2 + 2 * kPi * i / count;
        const double radius = (innerRatio > 0 && (i % 2)) ? innerRatio : 1.0;
        xs[i] = radius * std::cos(angle);
        ys[i] = radius * std::sin(angle);
    }

    const auto [minX, maxX] = std::minmax_element(xs.begin(), xs.end());
    const auto [minY, maxY] = std::minmax_element(ys.begin(), ys.end());
    const double spanX = *maxX - *minX;
    const double spanY = *maxY - *minY;

    std::vector<CPoint> points(count);
    for (int i = 0; i < count; ++i)
        points[i] = box.At((xs[i] - *minX) / spanX, (ys[i] - *minY) / spanY);
    return points;
}

std::vector<CPoint> PolygonPoints(ShapeKind kind, const Box& b)
{
    switch (kind)
    {
    case ShapeKind::Triangle:
        return { b.At(0.5, 0), b.At(1, 1), b.At(0, 1) };
    case ShapeKind::RightTriangle:
        return { b.At(0, 0), b.At(1, 1), b.At(0, 1) };
    case ShapeKind::Diamond:
        return { b.At(0.5, 0), b.At(1, 0.5), b.At(0.5, 1), b.At(0, 0.5) };
    case ShapeKind::Pentagon:
        return RegularPolygon(b, 5, 0);
    case ShapeKind::Hexagon:
        return { b.At(0.25, 0), b.At(0.75, 0), b.At(1, 0.5), b.At(0.75, 1), b.At(0.25, 1), b.At(0, 0.5) };
    case ShapeKind::Arrow:
        return { b.At(0, 0.3), b.At(0.55, 0.3), b.At(0.55, 0), b.At(1, 0.5),
                 b.At(0.55, 1), b.At(0.55, 0.7), b.At(0, 0.7) };
    case ShapeKind::Star:
        return RegularPolygon(b, 5, 0.4);
    default:
        return {};
    }
}

// 하트 윤곽을 현재 경로에 추가한다. BeginPath ~ EndPath 사이에서 호출해야 한다.
void AddHeartFigure(CDC& dc, const Box& b)
{
    // 단위 상자 기준 베지어 곡선 4개
    const CPoint start = b.At(0.5, 0.25);
    const CPoint curves[] = {
        b.At(0.5, 0.0),  b.At(0.0, 0.0),  b.At(0.0, 0.3),
        b.At(0.0, 0.6),  b.At(0.35, 0.75), b.At(0.5, 1.0),
        b.At(0.65, 0.75), b.At(1.0, 0.6),  b.At(1.0, 0.3),
        b.At(1.0, 0.0),  b.At(0.5, 0.0),  b.At(0.5, 0.25),
    };

    dc.MoveTo(start);
    dc.PolyBezierTo(curves, static_cast<int>(std::size(curves)));
    dc.CloseFigure();
}

// 도형을 GDI 호출로 내보낸다. 경로 밖에서 부르면 바로 그려지고, 경로 안에서 부르면 경로에 추가된다.
// 하트는 베지어 경로라서 항상 경로 안에서 불러야 한다.
void Emit(CDC& dc, ShapeKind kind, CPoint p0, CPoint p1)
{
    if (kind == ShapeKind::Line)
    {
        dc.MoveTo(p0);
        dc.LineTo(p1);
        dc.LineTo(p1.x + 1, p1.y);   // LineTo는 끝점을 빼고 그리므로 끝 픽셀을 보충
        return;
    }

    // GDI 도형 함수는 오른쪽/아래쪽 경계를 빼고 그리므로 1을 더한다.
    const CRect rect((std::min)(p0.x, p1.x), (std::min)(p0.y, p1.y),
        (std::max)(p0.x, p1.x) + 1, (std::max)(p0.y, p1.y) + 1);
    const Box box{ static_cast<double>(rect.left), static_cast<double>(rect.top),
                   static_cast<double>(rect.right - 1), static_cast<double>(rect.bottom - 1) };

    switch (kind)
    {
    case ShapeKind::Ellipse:
        dc.Ellipse(rect);
        break;
    case ShapeKind::Rectangle:
        dc.Rectangle(rect);
        break;
    case ShapeKind::RoundRect:
    {
        const int radius = (std::max)(2, (std::min)(rect.Width(), rect.Height()) / 3);
        dc.RoundRect(rect, CPoint(radius, radius));
        break;
    }
    case ShapeKind::Heart:
        AddHeartFigure(dc, box);
        break;
    default:
    {
        const std::vector<CPoint> points = PolygonPoints(kind, box);
        if (!points.empty())
            dc.Polygon(points.data(), static_cast<int>(points.size()));
        break;
    }
    }
}
}

void Draw(CDC& dc, ShapeKind kind, CPoint p0, CPoint p1)
{
    if (kind == ShapeKind::Heart)
    {
        dc.BeginPath();
        Emit(dc, kind, p0, p1);
        dc.EndPath();
        dc.StrokeAndFillPath();
        return;
    }
    Emit(dc, kind, p0, p1);
}

void AddPath(CDC& dc, ShapeKind kind, CPoint p0, CPoint p1)
{
    Emit(dc, kind, p0, p1);
}

void CreateOutlinePen(CPen& pen, ShapeKind kind, const ShapeStyle& style)
{
    if (!style.outline)
    {
        pen.CreateStockObject(NULL_PEN);
    }
    else if (style.width <= 1)
    {
        pen.CreatePen(PS_SOLID, 1, style.outlineColor);
    }
    else
    {
        LOGBRUSH lb{ BS_SOLID, style.outlineColor, 0 };
        const DWORD join = UsesMiterJoin(kind) ? PS_JOIN_MITER : PS_JOIN_ROUND;
        pen.CreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | join, style.width, &lb);
    }
}

void Render(CDC& dc, ShapeKind kind, CPoint p0, CPoint p1, const ShapeStyle& style)
{
    CPen pen;
    CreateOutlinePen(pen, kind, style);

    CBrush brush;
    if (style.fill)
        brush.CreateSolidBrush(style.fillColor);
    else
        brush.CreateStockObject(NULL_BRUSH);

    CPen* oldPen = dc.SelectObject(&pen);
    CBrush* oldBrush = dc.SelectObject(&brush);
    Draw(dc, kind, p0, p1);
    dc.SelectObject(oldBrush);
    dc.SelectObject(oldPen);
}

CPoint Constrain(ShapeKind kind, CPoint start, CPoint current)
{
    const int dx = current.x - start.x;
    const int dy = current.y - start.y;
    const int sx = dx < 0 ? -1 : 1;
    const int sy = dy < 0 ? -1 : 1;
    const int ax = std::abs(dx);
    const int ay = std::abs(dy);

    if (kind == ShapeKind::Line)
    {
        if (ax > ay * 2)
            return CPoint(current.x, start.y);
        if (ay > ax * 2)
            return CPoint(start.x, current.y);
    }

    const int d = (std::max)(ax, ay);
    return CPoint(start.x + sx * d, start.y + sy * d);
}

bool UsesMiterJoin(ShapeKind kind)
{
    switch (kind)
    {
    case ShapeKind::Rectangle:
    case ShapeKind::Triangle:
    case ShapeKind::RightTriangle:
    case ShapeKind::Diamond:
    case ShapeKind::Pentagon:
    case ShapeKind::Hexagon:
    case ShapeKind::Arrow:
    case ShapeKind::Star:
        return true;
    default:
        return false;
    }
}
}
