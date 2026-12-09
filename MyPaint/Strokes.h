#pragma once

// 자유 그리기 자국(연필, 브러시, 캘리그래피, 지우개)의 한 구간을 그린다.
// 캔버스에서 그리는 중인 자국과 자국 객체가 같은 코드를 쓴다. 좌표는 이미지 좌표다.
namespace Strokes
{
// 끝이 각진 굵은 선 (연필, 지우개)
void DrawSquareLine(CDC& dc, CPoint a, CPoint b, int width, COLORREF color);
// 끝이 둥근 굵은 선 (브러시)
void DrawRoundLine(CDC& dc, CPoint a, CPoint b, int width, COLORREF color);
// 납작한 펜촉 (캘리그래피). 펜촉은 direction 방향으로 기울어져 있다(기본은 오른쪽 위 45도).
void DrawCalligraphy(CDC& dc, CPoint a, CPoint b, int nib, COLORREF color, CPoint direction = CPoint(1, -1));
// 리본 크기 값(width)에 해당하는 캘리그래피 펜촉 크기
int CalligraphyNib(int width);
// 캘리그래피 펜촉의 반 대각선 길이 (direction 한 칸당 픽셀)
int CalligraphyHalfNib(int nib);
}
