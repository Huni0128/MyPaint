#pragma once
#include "PaintTypes.h"

struct ShapeStyle
{
	COLORREF outlineColor = RGB(0, 0, 0);
	COLORREF fillColor = RGB(255, 255, 255);
	bool outline = true;
	bool fill = false;
	int width = 1;
};

// 도형 기하. 캔버스 그리기와 리본 아이콘이 같은 코드를 쓴다.
namespace Shapes
{
// p0, p1을 대각선 끝점으로 하는 상자에 도형을 그린다(끝점 포함).
// 펜과 브러시는 호출자가 미리 선택해 둔다. NULL_PEN, NULL_BRUSH도 된다.
void Draw(CDC& dc, ShapeKind kind, CPoint p0, CPoint p1);
// style대로 펜과 브러시를 만들어 그린다.
void Render(CDC& dc, ShapeKind kind, CPoint p0, CPoint p1, const ShapeStyle& style);

// 도형 윤곽을 현재 경로에 추가한다. BeginPath ~ EndPath 사이에서 호출한다(판정, 경계 계산용).
void AddPath(CDC& dc, ShapeKind kind, CPoint p0, CPoint p1);
// style의 윤곽선 펜. 윤곽선이 없으면 NULL_PEN
void CreateOutlinePen(CPen& pen, ShapeKind kind, const ShapeStyle& style);

// Shift 키 보정: 선은 45도 단위, 나머지는 정사각형 상자
CPoint Constrain(ShapeKind kind, CPoint start, CPoint current);

// 윤곽선 모서리를 각지게 그릴 도형인지
bool UsesMiterJoin(ShapeKind kind);
}
