#pragma once

// 그림판 전체가 공유하는 도구 종류, 설정 값, 사용자 정의 메시지

// 순서는 Resource.h의 IDM_TOOL_SELECT ~ IDM_TOOL_MAGNIFIER와 같다.
enum class Tool { Select, Pencil, Brush, Eraser, Fill, Picker, Text, Magnifier, Shape };

enum class BrushKind { Round, Calligraphy, Airbrush, Count };

enum class ShapeKind
{
    Line, Ellipse, Rectangle, RoundRect,
    Triangle, RightTriangle, Diamond, Pentagon,
    Hexagon, Arrow, Star, Heart,
    Count
};

// 90도 단위 회전/대칭
enum class FlipRotate { RotateRight, RotateLeft, Rotate180, FlipHorizontal, FlipVertical };

// 도형/텍스트 객체의 방향. 원래 모양을 가로로 뒤집고(mirror) 시계 방향으로 turns × 90도 돌린 것이다.
// 객체의 상자(도형)나 글자 영역(텍스트)은 돌린 뒤의 모양을 감싸는 이미지 좌표 사각형이다.
struct Orientation
{
    int turns = 0;             // 0 ~ 3
    bool mirror = false;
    bool IsIdentity() const { return turns == 0 && !mirror; }
};

constexpr int kSizeCount = 8;
constexpr int kSizes[kSizeCount] = { 1, 2, 3, 5, 8, 12, 16, 24 };
constexpr int kCustomColorCount = 10;

// 현재 선택된 도구와 색, 보기 설정
struct PaintState
{
    PaintState()
    {
        customColors.fill(CLR_INVALID);
        font.lfHeight = -24;
        font.lfWeight = FW_NORMAL;
        font.lfCharSet = DEFAULT_CHARSET;
        font.lfQuality = ANTIALIASED_QUALITY;
        wcscpy_s(font.lfFaceName, L"맑은 고딕");
    }

    int StrokeWidth() const { return kSizes[sizeIndex]; }
    int EraserSize() const { return (std::max)(4, kSizes[sizeIndex] * 2 + 2); }
    COLORREF& ActiveColor() { return activeColor == 1 ? color1 : color2; }

    Tool tool = Tool::Pencil;
    Tool prevTool = Tool::Pencil;   // 색 선택 도구를 쓴 뒤 돌아갈 도구
    BrushKind brush = BrushKind::Round;
    ShapeKind shape = ShapeKind::Rectangle;
    bool outline = true;            // 도형 윤곽선 (색 1)
    bool fill = false;              // 도형 채우기 (색 2)
    int sizeIndex = 2;

    COLORREF color1 = RGB(0, 0, 0);
    COLORREF color2 = RGB(255, 255, 255);
    int activeColor = 1;            // 팔레트를 누르면 바뀌는 색 (1 또는 2)
    std::array<COLORREF, kCustomColorCount> customColors;

    LOGFONTW font{};                // 텍스트 도구 글꼴 (lfHeight는 이미지 픽셀 단위)
    double zoom = 1.0;
    bool showGrid = false;
};

// 자식 창 → 대화 상자: UI 갱신 요청 (wParam: RefreshFlags)
constexpr UINT WM_APP_REFRESH = WM_APP + 1;
// 리본 팔레트 클릭 (wParam: COLORREF, lParam: 0 = 왼쪽 버튼, 1 = 오른쪽 버튼)
constexpr UINT WM_APP_PALETTE = WM_APP + 2;

enum RefreshFlags : WPARAM
{
    kRefreshStatus = 0x1,
    kRefreshRibbon = 0x2,
    kRefreshTitle = 0x4,
    kRefreshAll = 0x7,
};
