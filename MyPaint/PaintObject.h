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
};

struct TextObject
{
    CString text;              // 줄 바꿈은 \r\n
    CPoint origin;             // 왼쪽 위, 이미지 좌표
    LOGFONTW font{};           // lfHeight는 이미지 픽셀 단위
    COLORREF color = RGB(0, 0, 0);
};

using ObjectData = std::variant<ShapeObject, TextObject>;

struct PaintObject
{
    // 문서 안에서 고유한 번호. 실행 취소로 목록이 바뀌어도 같은 객체는 같은 번호를 유지한다.
    // 번호는 문서가 객체를 추가할 때 붙인다.
    ObjectId id = kNoObject;
    ObjectData data;
};

namespace PaintObjects
{
// 화면에 칠해지는 영역을 감싸는 사각형 (윤곽선 두께 포함, 이미지 좌표)
CRect Bounds(const PaintObject& object);

// point(이미지 좌표)가 객체를 가리키는지. tolerance만큼 바깥도 맞은 것으로 본다.
// 채우기가 없는 도형은 윤곽선 근처만 판정하고 안쪽은 비어 있는 것으로 본다.
bool HitTest(const PaintObject& object, CPoint point, int tolerance);

// 이미지 좌표계 DC에 그린다.
void Render(CDC& dc, const PaintObject& object);

// 객체 전체를 delta만큼 옮긴다.
void Offset(PaintObject& object, CSize delta);
}
