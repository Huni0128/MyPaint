#pragma once
#include "PaintTypes.h"
#include "Shapes.h"

// 비트맵 위에 놓이는, 나중에 다시 고칠 수 있는 객체.
// 종류별 정보는 std::variant에 담아 한 목록(std::vector<PaintObject>)에 섞어 둔다.
// 새 종류(예: 그림)를 추가하려면 데이터 구조체를 만들고 ObjectData에 넣는다.
// 그러면 아래 함수의 std::visit가 처리하지 않은 종류를 컴파일 오류로 알려 준다.

using ObjectId = uint32_t;
constexpr ObjectId kNoObject = 0;   // "선택 없음" 등 유효하지 않은 번호

struct ShapeObject
{
    ShapeKind kind = ShapeKind::Rectangle;
    CPoint p0;                 // 이미지 좌표. 선은 두 끝점, 나머지는 상자의 대각선 두 점
    CPoint p1;
    ShapeStyle style;          // 그릴 때 정해진 실제 색 (왼쪽/오른쪽 버튼 반영 후)
    Orientation orientation;   // 선은 끝점을 직접 옮기므로 항상 기본값
};

struct TextObject
{
    CString text;              // 줄 바꿈은 \r\n
    CPoint origin;             // 돌린 뒤 글자 영역의 왼쪽 위, 이미지 좌표
    LOGFONTW font{};           // lfHeight는 이미지 픽셀 단위
    COLORREF color = RGB(0, 0, 0);
    Orientation orientation;
};

using ObjectData = std::variant<ShapeObject, TextObject>;

struct PaintObject
{
    // 문서 안에서 고유한 번호. 실행 취소로 목록이 바뀌어도 같은 객체는 같은 번호를 유지한다.
    // 번호는 문서가 객체를 추가할 때 붙인다.
    ObjectId id = kNoObject;
    ObjectData data;
};

// 리본/메뉴에서 바꾼 속성. 선택한 객체에 PaintState의 해당 값을 적용할 때 쓴다.
// 색 대응은 왼쪽 버튼으로 그릴 때와 같다: 색 1 = 윤곽선(텍스트는 글자색), 색 2 = 채우기. 글꼴은 텍스트에만 있다.
enum class StyleProperty { Color1, Color2, Width, OutlineFill, Font };

// 채우기 도구로 누른 객체의 부분. Outline은 도형의 윤곽선과 선, Text는 글자
enum class ObjectPart { None, Interior, Outline, Text };

// 크기 조절 핸들. 도형은 상자의 모서리 4개 + 변 4개, 선은 두 끝점(Start = p0, End = p1).
enum class ResizeHandle { None, TopLeft, Top, TopRight, Right, BottomRight, Bottom, BottomLeft, Left, Start, End };

namespace PaintObjects
{
// 화면에 칠해지는 영역을 감싸는 사각형 (윤곽선 두께 포함, 이미지 좌표)
CRect Bounds(const PaintObject& object);

// point(이미지 좌표)가 객체를 가리키는지. tolerance만큼 바깥도 맞은 것으로 본다.
// 채우기가 없는 도형은 윤곽선 근처만 판정하고 안쪽은 비어 있는 것으로 본다.
bool HitTest(const PaintObject& object, CPoint point, int tolerance);

// 채우기 도구가 point에서 바꿀 부분. 윤곽선이 안쪽보다 우선한다.
// emptyInterior면 채우기가 꺼진 닫힌 도형의 안쪽(눈에 보이지 않는 부분)도 Interior로 본다.
ObjectPart PartAt(const PaintObject& object, CPoint point, int tolerance, bool emptyInterior);
// part의 색을 바꾼다. Interior면 채우기를 켠다. 실제로 바뀌었으면 true
bool SetPartColor(PaintObject& object, ObjectPart part, COLORREF color);

// 이미지 좌표계 DC에 그린다.
void Render(CDC& dc, const PaintObject& object);

// 객체 전체를 delta만큼 옮긴다.
void Offset(PaintObject& object, CSize delta);

// 크기가 frame인 이미지 전체를 op대로 돌리거나 뒤집을 때, 객체가 같은 자리를 따라가게 옮기고 방향을 바꾼다.
void Transform(PaintObject& object, FlipRotate op, CSize frame);
// 객체 하나를 자기 상자의 가운데를 기준으로 돌리거나 뒤집는다.
void TransformInPlace(PaintObject& object, FlipRotate op);

// state의 property 값을 객체에 적용한다. 그 속성이 없는 종류(예: 텍스트의 두께)는 그대로 둔다.
// 실제로 바뀌었으면 true
bool ApplyStyle(PaintObject& object, StyleProperty property, const PaintState& state);

// 도형을 새로 그릴 때와 같은 규칙으로 윤곽선/채우기 여부를 정한다.
// 선은 채우기가 없고, 채우기가 없으면 윤곽선은 항상 켠다(아무것도 안 보이는 도형 방지).
void SetOutlineFill(ShapeStyle& style, ShapeKind kind, bool outline, bool fill);

// 객체가 가진 핸들 목록. 크기를 조절할 수 없는 종류(텍스트)는 비어 있다.
std::vector<ResizeHandle> ResizeHandles(const PaintObject& object);

// 도형의 상자: 두 점을 정규화한 것 (right, bottom도 그 픽셀을 포함하는 좌표)
CRect ShapeBox(const ShapeObject& shape);

// original을 기준으로 handle을 target(이미지 좌표)으로 끈 결과를 object에 쓴다.
// 상자 핸들: target은 움직이는 변의 새 좌표. 반대쪽 변을 넘거나 겹치지 못하게 막아 크기가 0이 되지 않는다.
// 선 핸들: target은 끝점의 새 위치. 다른 끝점과 같아지면 바꾸지 않는다.
// keepRatio: 상자는 처음 가로세로 비율을 유지하고, 선은 처음 각도를 유지한다.
// 결과가 지금 object와 다르면 true
bool Resize(PaintObject& object, const PaintObject& original, ResizeHandle handle, CPoint target, bool keepRatio);
}
